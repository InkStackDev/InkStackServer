#include "ArticleSubscriptionNotifyService.hpp"

#include "../Config/AppConfig.hpp"
#include "../Domain/ArticleTypes.hpp"
#include "../Event/EventDefine.hpp"
#include "../I18n/I18n.hpp"
#include "../I18n/MessageCatalog.hpp"
#include "../Repository/ArticleRepository.hpp"
#include "../Repository/SubscriptionRepository.hpp"
#include "../Repository/UserRepository.hpp"
#include "../Servlets/Subscription/SubscriptionPage.hpp"
#include "../Util/Util.hpp"
#include "DB/SubscriptionInfo.hpp"
#include "SystemSettingsService.hpp"

#include <Chen/DB/Redis.hpp>
#include <Chen/Ds/EventBus.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/StringUtil.hpp>

#include <map>
#include <string>
#include <utility>
#include <vector>

static constexpr int32_t kSubscriberBatchSize = 200;
static const char* kNotifyClaimPrefix = "article:sub_notify:";

static std::string EscapeHtmlText(const std::string& value)
{
    std::string out;
    out.reserve(value.size());
    for (char ch : value) {
        switch (ch) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        case '"':
            out += "&quot;";
            break;
        case '\'':
            out += "&#39;";
            break;
        default:
            out += ch;
            break;
        }
    }
    return out;
}

static std::string SanitizeSubject(const std::string& value)
{
    std::string out;
    out.reserve(value.size());
    for (char ch : value) {
        if (ch == '\r' || ch == '\n') {
            out += ' ';
            continue;
        }
        out += ch;
    }
    return out;
}

static std::string ResolveNotificationBaseUrl()
{
    std::string base = NormalizePublicBaseUrlCandidate(GetPublicBaseUrl());
    if (!IsAbsoluteHttpBaseUrl(base)) {
        base = NormalizePublicBaseUrlCandidate(GetGithubOAuth().frontend_base);
    }
    if (!IsAbsoluteHttpBaseUrl(base)) {
        return "";
    }
    while (!base.empty() && base.back() == '/') {
        base.pop_back();
    }
    return base;
}

static bool ClaimArticleNotification(int64_t article_id)
{
    const std::string key = std::string(kNotifyClaimPrefix) + std::to_string(article_id);
    auto reply = chen::RedisUtil::Cmd(GetRedisPoolName(), "SET %s 1 NX", key.c_str());
    if (!reply) {
        ERROR(LOG_ROOT()) << "claim article subscription notification failed, article_id=" << article_id;
        return false;
    }
    if (reply->type == REDIS_REPLY_STATUS) {
        return true;
    }
    if (reply->type == REDIS_REPLY_NIL) {
        INFO(LOG_ROOT()) << "article subscription notification already dispatched, article_id=" << article_id;
        return false;
    }
    ERROR(LOG_ROOT()) << "claim article subscription notification unexpected reply, article_id=" << article_id
                      << " type=" << reply->type;
    return false;
}

static std::string ResolveNotifyLanguage(
    const DB::SubscriptionInfo::ptr& subscription,
    const DB::SystemSettingsInfo::ptr& settings)
{
    std::string lang = I18n::NormalizeLanguage(subscription ? subscription->getLang() : "");
    if (lang.empty() && settings) {
        lang = I18n::NormalizeLanguage(settings->getLanguage());
    }
    if (lang.empty()) {
        lang = I18n::DefaultLanguage();
    }
    return lang;
}

static std::string RenderNotifySubject(const std::string& lang, const std::string& site_name, const std::string& title)
{
    std::map<std::string, std::string> params;
    params["site"] = site_name;
    params["title"] = title;
    return SanitizeSubject(
        MessageCatalogRegistry::GetInstance()->render(lang, "email.subscription.article.subject", params));
}

static std::string RenderNotifyHtml(
    const std::string& lang,
    const std::string& site_name,
    const std::string& title,
    const std::string& author_name,
    const std::string& article_url,
    const std::string& unsubscribe_url)
{
    auto catalog = MessageCatalogRegistry::GetInstance();
    std::map<std::string, std::string> params;
    params["site"] = EscapeHtmlText(site_name);
    params["author"] = EscapeHtmlText(author_name);

    std::string intro = catalog->render(lang, "email.subscription.article.intro", params);
    std::string read_text = catalog->render(lang, "email.subscription.article.read");
    std::string reason = catalog->render(lang, "email.subscription.article.reason", params);
    std::string unsubscribe_text = catalog->render(lang, "email.subscription.unsubscribe");
    std::string footer = catalog->render(lang, "email.subscription.footer");

    std::string html = "<div style=\"max-width:560px;margin:0 auto;padding:32px 24px;font-family:-apple-system,"
                       "BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;color:#1a1a1a\">"
                       "<h1 style=\"font-size:20px;margin:0 0 24px\">"
        + EscapeHtmlText(site_name) + "</h1><p style=\"font-size:15px;line-height:1.7;color:#444\">" + intro
        + "</p><h2 style=\"font-size:18px;line-height:1.5;margin:24px 0 8px\">" + EscapeHtmlText(title) + "</h2>";
    if (!author_name.empty()) {
        std::map<std::string, std::string> author_params;
        author_params["author"] = EscapeHtmlText(author_name);
        html += "<p style=\"font-size:13px;color:#888;margin:0\">"
            + catalog->render(lang, "email.subscription.article.by", author_params) + "</p>";
    }
    html += "<p style=\"margin:28px 0\"><a href=\"" + EscapeHtmlText(article_url)
        + "\" style=\"display:inline-block;padding:12px 24px;background:#1a1a1a;color:#fff;border-radius:8px;"
          "text-decoration:none\">"
        + read_text + "</a></p><p style=\"font-size:13px;color:#888\">" + reason
        + "</p><p style=\"font-size:13px;color:#888\"><a href=\"" + EscapeHtmlText(unsubscribe_url)
        + "\" style=\"color:#888\">" + unsubscribe_text
        + "</a></p>"
          "<p style=\"font-size:12px;color:#bbb\">"
        + footer + "</p></div>";
    return html;
}

void ArticleSubscriptionNotifyService::Enqueue(int64_t article_id)
{
    if (article_id <= 0) {
        return;
    }
    EventArticleSubscriptionNotifyData data = {};
    data.article_id = article_id;
    chen::EventBusMgr::GetInstance()->emitAsync(EVENT_TYPE_ARTICLE_SUBSCRIPTION_NOTIFY, std::move(data));
}

void ArticleSubscriptionNotifyService::Dispatch(int64_t article_id)
{
    auto db = GetDB();
    if (!db) {
        ERROR(LOG_ROOT()) << "article subscription notify: get db failed, article_id=" << article_id;
        return;
    }
    auto article = ArticleRepository::Get(article_id, db);
    if (!article || article->getIsDeleted() || article->getState() != ArticleStatus::PUBLISHED) {
        INFO(LOG_ROOT()) << "article subscription notify skipped, article not publicly visible, article_id="
                         << article_id;
        return;
    }

    auto settings = SystemSettingsServiceRegistry::GetInstance()->get();
    if (!settings || settings->getSmtpHost().empty() || settings->getSmtpPort() <= 0
        || settings->getSmtpPort() > 65535) {
        WARN(LOG_ROOT()) << "article subscription notify skipped, smtp not configured, article_id=" << article_id;
        return;
    }
    bool use_ssl = false;
    if (!ResolveSmtpTls(settings->getSmtpEncryption(), use_ssl)) {
        ERROR(LOG_ROOT()) << "article subscription notify skipped, unsupported smtp encryption="
                          << settings->getSmtpEncryption() << ", article_id=" << article_id;
        return;
    }
    const std::string base_url = ResolveNotificationBaseUrl();
    if (base_url.empty()) {
        ERROR(LOG_ROOT()) << "article subscription notify skipped, public base url is not configured, article_id="
                          << article_id;
        return;
    }

    const std::string site_name = settings->getSiteName();
    std::string author_name;
    auto author = UserRepository::Get(article->getUserId(), db);
    if (author) {
        author_name = author->getName();
    }
    const std::string article_url = base_url + "/article/" + std::to_string(article->getId());

    int64_t last_id = 0;
    int32_t queued = 0;
    bool claimed = false;
    while (true) {
        std::vector<DB::SubscriptionInfo::ptr> subscriptions;
        if (!SubscriptionRepository::ListSubscribedAfter(last_id, kSubscriberBatchSize, subscriptions, db)) {
            ERROR(LOG_ROOT()) << "article subscription notify: list subscribers failed, article_id=" << article_id;
            return;
        }
        if (subscriptions.empty()) {
            break;
        }
        for (const auto& subscription : subscriptions) {
            if (!subscription) {
                continue;
            }
            last_id = subscription->getId();
            if (!claimed) {
                if (!ClaimArticleNotification(article_id)) {
                    return;
                }
                claimed = true;
            }
            if (subscription->getUnsubscribeToken().empty()) {
                WARN(LOG_ROOT()) << "article subscription notify skipped subscriber without unsubscribe token, id="
                                 << subscription->getId() << ", article_id=" << article_id;
                continue;
            }

            const std::string lang = ResolveNotifyLanguage(subscription, settings);
            const std::string unsubscribe_url = base_url + "/api/v1/subscriptions/unsubscribe?token="
                + chen::StringUtil::UrlEncode(subscription->getUnsubscribeToken(), false);
            chen::EMailConf mail_conf = {
                .from_address = settings->getSmtpUsername(),
                .from_passwd = settings->getSmtpPassword(),
                .title = RenderNotifySubject(lang, site_name, article->getTitle()),
                .body =
                    RenderNotifyHtml(lang, site_name, article->getTitle(), author_name, article_url, unsubscribe_url),
                .to_address = {subscription->getEmail()},
                .cc_address = {},
                .bcc_address = {settings->getFromEmail()}
            };
            auto mail = chen::EMail::Create(mail_conf);
            if (!mail) {
                ERROR(LOG_ROOT()) << "article subscription notify: create email failed, subscription_id="
                                  << subscription->getId() << ", article_id=" << article_id;
                continue;
            }

            EventUserSendCodeData data = {};
            data.email = mail;
            data.smtp_host = settings->getSmtpHost();
            data.port = static_cast<uint16_t>(settings->getSmtpPort());
            data.use_ssl = use_ssl;
            chen::EventBusMgr::GetInstance()->emitAsync(EVENT_TYPE_SUBSCRIPTION, std::move(data));
            queued++;
        }
        if (subscriptions.size() < static_cast<size_t>(kSubscriberBatchSize)) {
            break;
        }
    }

    INFO(LOG_ROOT()) << "article subscription notify dispatched, article_id=" << article_id << " queued=" << queued;
}

#include "SubscriptionService.hpp"

#include "../Config/AppConfig.hpp"
#include "../Event/EventDefine.hpp"
#include "../I18n/I18n.hpp"
#include "../I18n/MessageCatalog.hpp"
#include "../Message/MessagePush.hpp"
#include "../Repository/SubscriptionRepository.hpp"
#include "../Repository/UserRepository.hpp"
#include "../Util/Util.hpp"
#include "NotificationService.hpp"
#include "SystemSettingsService.hpp"

#include <Chen/DB/Redis.hpp>
#include <Chen/Ds/EventBus.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/JsonUtil.hpp>
#include <Chen/Util/RandomUtil.hpp>
#include <Chen/Util/StringUtil.hpp>
#include <Chen/Util/TimeUtil.hpp>
#include <json/json.h>

#include <map>

static constexpr int64_t kConfirmExpireSec = 24 * 60 * 60;

static std::string NormalizeEmail(const std::string& email)
{
    std::string value = email;
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
        value.erase(value.begin());
    }
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) {
        value.pop_back();
    }
    for (char& ch : value) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return value;
}

static std::string NormalizeSource(const std::string& source)
{
    if (source == "article" || source == "home" || source == "footer") {
        return source;
    }
    return "unknown";
}

static int64_t ResolveSubscriptionUserId(const DB::SubscriptionInfo::ptr& info, chen::IDB::ptr conn)
{
    if (!info) {
        return 0;
    }
    if (info->getUserId() > 0) {
        auto user = UserRepository::Get(info->getUserId(), conn);
        if (user) {
            return user->getId();
        }
    }
    auto user = UserRepository::GetByEmail(info->getEmail(), conn);
    if (user) {
        return user->getId();
    }
    return 0;
}

static void NotifySubscriptionChanged(const DB::SubscriptionInfo::ptr& info, bool subscribed, chen::IDB::ptr conn)
{
    if (!info || !conn) {
        return;
    }
    const int64_t user_id = ResolveSubscriptionUserId(info, conn);
    if (user_id <= 0) {
        INFO(LOG_ROOT()) << "subscription change notification skipped, no matching user, id=" << info->getId();
        return;
    }

    NotificationData data{};
    data.user_id = user_id;
    data.type = "subscription";
    data.sender_id = 0;
    data.title_id =
        subscribed ? "notification.subscription.confirmed.title" : "notification.subscription.unsubscribed.title";
    data.content_id =
        subscribed ? "notification.subscription.confirmed.content" : "notification.subscription.unsubscribed.content";

    auto notif = NotificationService::AddNotification(data);
    if (!notif) {
        return;
    }

    Json::Value message;
    message["id"] = notif->getId();
    message["title"] = notif->getTitle();
    message["content"] = notif->getContent();
    message["title_id"] = notif->getTitleId();
    message["content_id"] = notif->getContentId();
    message["params"] = Json::Value(Json::objectValue);
    message["type"] = notif->getType();
    message["sender_id"] = notif->getSenderId();
    message["is_read"] = false;
    message["create_time"] = notif->getCreateTime();
    SendNotificationToUser(user_id, chen::JsonUtil::ToString(message));
}

static bool SendConfirmMail(
    const std::string& email,
    const std::string& lang,
    const std::string& base_url,
    const std::string& confirm_token,
    const std::string& unsubscribe_token,
    const std::string& site_name,
    bool& smtp_ok)
{
    smtp_ok = false;
    auto settings = SystemSettingsServiceRegistry::GetInstance()->get();
    if (!settings || settings->getSmtpHost().empty() || settings->getSmtpPort() <= 0
        || settings->getSmtpPort() > 65535) {
        return false;
    }
    bool use_ssl = false;
    if (!ResolveSmtpTls(settings->getSmtpEncryption(), use_ssl)) {
        ERROR(LOG_ROOT()) << "unsupported smtp encryption: " << settings->getSmtpEncryption();
        return false;
    }
    smtp_ok = true;

    const std::string confirm_url =
        base_url + "/api/v1/subscriptions/confirm?token=" + chen::StringUtil::UrlEncode(confirm_token, false);
    const std::string unsubscribe_url =
        base_url + "/api/v1/subscriptions/unsubscribe?token=" + chen::StringUtil::UrlEncode(unsubscribe_token, false);

    std::map<std::string, std::string> params;
    params["site"] = site_name;

    std::string subject = MessageCatalogRegistry::GetInstance()->render(lang, "email.subscription.subject", params);
    std::string intro = MessageCatalogRegistry::GetInstance()->render(lang, "email.subscription.intro", params);
    std::string confirm_text = MessageCatalogRegistry::GetInstance()->render(lang, "email.subscription.confirm");
    std::string validity = MessageCatalogRegistry::GetInstance()->render(lang, "email.subscription.validity");
    std::string ignore = MessageCatalogRegistry::GetInstance()->render(lang, "email.subscription.ignore");
    std::string unsubscribe_text =
        MessageCatalogRegistry::GetInstance()->render(lang, "email.subscription.unsubscribe");
    std::string footer = MessageCatalogRegistry::GetInstance()->render(lang, "email.subscription.footer");

    std::string html = "<div style=\"max-width:520px;margin:0 auto;padding:32px 24px;font-family:-apple-system,"
                       "BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;color:#1a1a1a\">"
                       "<h1 style=\"font-size:20px;margin:0 0 24px\">"
        + site_name + "</h1><p style=\"font-size:15px;line-height:1.7;color:#444\">" + intro
        + "</p><p style=\"margin:28px 0\"><a href=\"" + confirm_url
        + "\" style=\"display:inline-block;padding:12px 24px;background:#1a1a1a;color:#fff;border-radius:8px;"
          "text-decoration:none\">"
        + confirm_text + "</a></p><p style=\"font-size:13px;color:#888\">" + validity
        + "</p><p style=\"font-size:13px;color:#888\">" + ignore
        + "</p><p style=\"font-size:13px;color:#888\"><a href=\"" + unsubscribe_url + "\" style=\"color:#888\">"
        + unsubscribe_text + "</a></p><p style=\"font-size:12px;color:#bbb\">" + footer + "</p></div>";

    std::string smtp_username = settings->getSmtpUsername();
    std::string smtp_password = settings->getSmtpPassword();
    std::string from_email = settings->getFromEmail();

    chen::EMailConf mail_conf = {
        .from_address = smtp_username,
        .from_passwd = smtp_password,
        .title = subject,
        .body = html,
        .to_address = {email},
        .cc_address = {},
        .bcc_address = {from_email}
    };

    auto mail = chen::EMail::Create(mail_conf);

    {
        EventUserSendCodeData data = {};
        data.email = mail;
        data.smtp_host = settings->getSmtpHost();
        data.port = static_cast<uint16_t>(settings->getSmtpPort());
        data.use_ssl = use_ssl;
        chen::EventBusMgr::GetInstance()->emitAsync(EVENT_TYPE_SUBSCRIPTION, std::move(data));
    }

    return true;
}

SubscriptionService::Code SubscriptionService::Subscribe(
    const std::string& raw_email,
    const std::string& raw_source,
    const std::string& lang,
    const std::string& base_url,
    int64_t user_id,
    std::string& status)
{
    status.clear();
    const std::string email = NormalizeEmail(raw_email);
    if (!IsEmail(email)) {
        return Code::InvalidEmail;
    }
    const std::string source = NormalizeSource(raw_source);

    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }

    auto settings = SystemSettingsServiceRegistry::GetInstance()->get();
    if (!settings || settings->getSmtpHost().empty() || settings->getSmtpPort() <= 0) {
        return Code::SmtpNotConfigured;
    }

    DB::SubscriptionInfo::ptr info;
    if (SubscriptionRepository::GetByEmail(email, info, db)) {
        if (info->getStatus() == 2) {
            status = "subscribed";
            return Code::Ok;
        }
    }

    const std::string rate_key = "sub:rate:" + email;
    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "SET %s 1 NX EX 60", rate_key.c_str());
    if (!rpy) {
        return Code::DbError;
    }
    if (rpy->type != REDIS_REPLY_STATUS) {
        return Code::TooFrequent;
    }

    const int64_t now = chen::TimeUtil::GetCurrentSec();
    std::string normalized_lang = I18n::NormalizeLanguage(lang);
    if (normalized_lang.empty()) {
        normalized_lang = I18n::DefaultLanguage();
    }
    const std::string confirm_token = chen::RandomUtil::RandString(32);
    const std::string unsubscribe_token = chen::RandomUtil::RandString(32);
    if (!info) {
        info = std::make_shared<DB::SubscriptionInfo>();
        info->setEmail(email);
        info->setUserId(user_id > 0 ? user_id : 0);
        info->setStatus(1);
        info->setSource(source);
        info->setLang(normalized_lang);
        info->setConfirmToken(confirm_token);
        info->setConfirmExpireTime(now + kConfirmExpireSec);
        info->setUnsubscribeToken(unsubscribe_token);
        info->setConfirmedAt(0);
        info->setUnsubscribedAt(0);
        info->setCreateTime(now);
        info->setUpdateTime(now);
        if (!SubscriptionRepository::Insert(info, db)) {
            return Code::DbError;
        }
    } else {
        info->setStatus(1);
        if (user_id > 0) {
            info->setUserId(user_id);
        }
        info->setSource(source);
        info->setLang(normalized_lang);
        info->setConfirmToken(confirm_token);
        info->setConfirmExpireTime(now + kConfirmExpireSec);
        if (info->getUnsubscribeToken().empty()) {
            info->setUnsubscribeToken(unsubscribe_token);
        }
        info->setUpdateTime(now);
        if (!SubscriptionRepository::Update(info, db)) {
            return Code::DbError;
        }
    }

    bool smtp_ok = false;
    if (!SendConfirmMail(
            email, lang, base_url, confirm_token,
            info->getUnsubscribeToken().empty() ? unsubscribe_token : info->getUnsubscribeToken(),
            settings->getSiteName(), smtp_ok)) {
        return smtp_ok ? Code::DbError : Code::SmtpNotConfigured;
    }
    status = "pending";
    return Code::Ok;
}

SubscriptionService::Code SubscriptionService::Confirm(const std::string& token)
{
    if (token.empty()) {
        return Code::InvalidToken;
    }
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    DB::SubscriptionInfo::ptr info;
    if (!SubscriptionRepository::GetByConfirmToken(token, info, db)) {
        return Code::InvalidToken;
    }
    if (info->getStatus() != 2 && info->getConfirmExpireTime() < chen::TimeUtil::GetCurrentSec()) {
        return Code::InvalidToken;
    }
    if (info->getStatus() == 2) {
        return Code::Ok;
    }
    const int64_t now = chen::TimeUtil::GetCurrentSec();
    info->setStatus(2);
    info->setConfirmedAt(now);
    info->setUpdateTime(now);
    if (!SubscriptionRepository::Update(info, db)) {
        return Code::DbError;
    }
    NotifySubscriptionChanged(info, true, db);
    return Code::Ok;
}

SubscriptionService::Code SubscriptionService::Unsubscribe(const std::string& token)
{
    if (token.empty()) {
        return Code::InvalidToken;
    }
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    DB::SubscriptionInfo::ptr info;
    if (!SubscriptionRepository::GetByUnsubscribeToken(token, info, db)) {
        return Code::InvalidToken;
    }
    if (info->getStatus() == 3) {
        return Code::Ok;
    }
    const int64_t now = chen::TimeUtil::GetCurrentSec();
    info->setStatus(3);
    info->setUnsubscribedAt(now);
    info->setUpdateTime(now);
    if (!SubscriptionRepository::Update(info, db)) {
        return Code::DbError;
    }
    NotifySubscriptionChanged(info, false, db);
    return Code::Ok;
}

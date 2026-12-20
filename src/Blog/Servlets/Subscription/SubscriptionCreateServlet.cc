#include "SubscriptionCreateServlet.hpp"

#include "../../I18n/I18n.hpp"
#include "../../I18n/MessageCatalog.hpp"
#include "../../Service/SubscriptionService.hpp"
#include "SubscriptionPage.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

SubscriptionCreateServlet::SubscriptionCreateServlet()
    : BlogServlet("SubscriptionCreateServlet")
{
}

int32_t SubscriptionCreateServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        Json::Value body;
        if (!chen::JsonUtil::FromString(body, request->getBody()) || !body.isObject()) {
            result->setErrno(PARAM_INVALID);
            break;
        }
        std::string email = body.get("email", "").asString();
        std::string source = body.get("source", "unknown").asString();
        if (email.empty()) {
            result->setErrno(PARAM_MISSING);
            break;
        }

        std::string status;
        const Viewer viewer = getViewer(request);
        auto code = SubscriptionService::Subscribe(
            email, source, I18n::ResolveLanguage(request), ResolvePublicBaseUrl(request), viewer.user_id, status);
        if (code == SubscriptionService::Code::InvalidEmail) {
            result->setErrno(PARAM_INVALID, "invalid email");
            break;
        }
        if (code == SubscriptionService::Code::TooFrequent) {
            result->setErrno(SUBSCRIPTION_TOO_FREQUENT);
            break;
        }
        if (code == SubscriptionService::Code::SmtpNotConfigured) {
            result->setErrno(SMTP_NOT_CONFIGURED);
            break;
        }
        if (code != SubscriptionService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }
        result->set("status", status);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

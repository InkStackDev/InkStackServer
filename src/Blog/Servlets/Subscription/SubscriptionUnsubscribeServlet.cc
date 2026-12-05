#include "SubscriptionUnsubscribeServlet.hpp"

#include "../../I18n/I18n.hpp"
#include "../../I18n/MessageCatalog.hpp"
#include "../../Service/SubscriptionService.hpp"
#include "SubscriptionPage.hpp"

SubscriptionUnsubscribeServlet::SubscriptionUnsubscribeServlet()
    : BlogServlet("SubscriptionUnsubscribeServlet")
{
}

int32_t SubscriptionUnsubscribeServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    const std::string lang = I18n::ResolveLanguage(request);
    const std::string token = request->getParam("token");
    const auto code = SubscriptionService::Unsubscribe(token);
    auto& catalog = *MessageCatalogRegistry::GetInstance();

    std::string title;
    std::string message;
    if (code == SubscriptionService::Code::Ok) {
        title = catalog.render(lang, "subscription.unsubscribe.success");
        message = catalog.render(lang, "subscription.unsubscribe.success_detail");
    } else if (code == SubscriptionService::Code::InvalidToken) {
        title = catalog.render(lang, "subscription.unsubscribe.fail");
        message = catalog.render(lang, "subscription.unsubscribe.fail_detail");
    } else {
        title = catalog.render(lang, "subscription.unsubscribe.fail");
        message = catalog.render(lang, "subscription.unsubscribe.error_detail");
    }

    response->setHeader("Content-Type", "text/html; charset=utf-8");
    response->setBody(RenderSubscriptionPage(title, message));
    return 0;
}

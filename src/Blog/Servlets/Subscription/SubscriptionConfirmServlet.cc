#include "SubscriptionConfirmServlet.hpp"

#include "../../I18n/I18n.hpp"
#include "../../I18n/MessageCatalog.hpp"
#include "../../Service/SubscriptionService.hpp"
#include "SubscriptionPage.hpp"

SubscriptionConfirmServlet::SubscriptionConfirmServlet()
    : BlogServlet("SubscriptionConfirmServlet")
{
}

int32_t SubscriptionConfirmServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    const std::string lang = I18n::ResolveLanguage(request);
    const std::string token = request->getParam("token");
    const auto code = SubscriptionService::Confirm(token);

    std::string title;
    std::string message;
    if (code == SubscriptionService::Code::Ok) {
        title = MessageCatalogRegistry::GetInstance()->render(lang, "subscription.confirm.success");
        message = MessageCatalogRegistry::GetInstance()->render(lang, "subscription.confirm.success_detail");
    } else if (code == SubscriptionService::Code::InvalidToken) {
        title = MessageCatalogRegistry::GetInstance()->render(lang, "subscription.confirm.fail");
        message = MessageCatalogRegistry::GetInstance()->render(lang, "subscription.confirm.fail_detail");
    } else {
        title = MessageCatalogRegistry::GetInstance()->render(lang, "subscription.confirm.fail");
        message = MessageCatalogRegistry::GetInstance()->render(lang, "subscription.confirm.error_detail");
    }

    response->setHeader("Content-Type", "text/html; charset=utf-8");
    response->setBody(RenderSubscriptionPage(title, message));
    return 0;
}

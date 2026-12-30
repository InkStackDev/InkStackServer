#include "TicketWatchServlet.hpp"

#include "../../Service/TicketCollaborationService.hpp"
#include "TicketServletHelper.hpp"

#include <json/json.h>

TicketWatchServlet::TicketWatchServlet()
    : BlogLoginedServlet("TicketWatchServlet")
{
}

int32_t TicketWatchServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        std::string type = request->getParam("ticket_type");
        int64_t ticket_id = request->getParamAs<int64_t>("ticket_id", 0);
        if (type.empty() || ticket_id <= 0) {
            result->setErrno(PARAM_MISSING);
            break;
        }
        Viewer viewer = getViewer(request);
        if (!viewer.valid()) {
            result->setErrno(NOT_LOGIN);
            break;
        }
        auto method = request->getMethod();
        if (method != chen::http::HttpMethod::POST && method != chen::http::HttpMethod::DELETE) {
            result->setErrno(METHOD_NOT_ALLOWED);
            break;
        }
        TicketCollaborationStats stats;
        auto rt = TicketCollaborationService::SetWatching(
            viewer, type, ticket_id, method == chen::http::HttpMethod::POST, stats);
        if (rt != TicketCollaborationService::Result::Ok) {
            SetTicketCollaborationError(result, rt, type);
            break;
        }
        Json::Value data(Json::objectValue);
        data["is_watching"] = stats.is_watching;
        data["watcher_count"] = static_cast<Json::Int64>(stats.watcher_count);
        result->setData(data);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

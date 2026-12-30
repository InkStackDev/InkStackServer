#include "TicketActivitiesServlet.hpp"

#include "../../Service/TicketCollaborationService.hpp"
#include "../../Util/Pagination.hpp"
#include "TicketServletHelper.hpp"

#include <json/json.h>

TicketActivitiesServlet::TicketActivitiesServlet()
    : BlogLoginedServlet("TicketActivitiesServlet")
{
}

int32_t TicketActivitiesServlet::handle(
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
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }
        std::vector<DB::TicketActivityInfo::ptr> rows;
        int64_t total = 0;
        auto rt = TicketCollaborationService::ListActivities(
            viewer, type, ticket_id, static_cast<int32_t>(page.offset()), page.size, rows, total);
        if (rt != TicketCollaborationService::Result::Ok) {
            SetTicketCollaborationError(result, rt, type);
            break;
        }
        Json::Value list(Json::arrayValue);
        for (const auto& row : rows) {
            list.append(BuildTicketActivityJson(row));
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

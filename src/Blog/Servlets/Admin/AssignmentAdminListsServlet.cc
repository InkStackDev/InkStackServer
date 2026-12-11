#include "AssignmentAdminListsServlet.hpp"

#include "../../Service/AdminAssignmentService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

AssignmentAdminListsServlet::AssignmentAdminListsServlet()
    : BlogAdminServlet("AssignmentAdminListsServlet")
{
}

int32_t AssignmentAdminListsServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }
        int32_t state = request->getParamAs<int32_t>("state", -1);

        std::vector<AdminAssignmentService::Item> infos;
        int64_t total = 0;
        if (!AdminAssignmentService::List(
                static_cast<uint64_t>(page.offset()), static_cast<uint64_t>(page.size), state, infos, total)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list;
        for (const auto& i : infos) {
            Json::Value item;
            item["id"] = i.id;
            item["name"] = i.name;
            item["subject_name"] = i.subject_name;
            item["end_time"] = i.end_time;
            item["status"] = i.status;
            item["priority"] = i.priority;
            item["create_time"] = i.create_time;
            item["description"] = i.description;
            item["file_type"] = i.file_type;
            item["file_size"] = i.file_size;
            if (!i.organization_name.empty()) {
                item["organization_name"] = i.organization_name;
            }
            if (!i.assigned_by.empty()) {
                item["assigned_by"] = i.assigned_by;
            }
            list.append(item);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

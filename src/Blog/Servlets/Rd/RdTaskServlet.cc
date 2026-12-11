#include "RdTaskServlet.hpp"

#include "../../Service/RdListService.hpp"
#include "../../Service/TaskService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"
#include "RdHelper.hpp"

RdTaskServlet::RdTaskServlet()
    : BlogLoginedServlet("RdTaskServlet")
{
}

int32_t RdTaskServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        int64_t id = request->getParamAs<int64_t>("id", 0);
        int64_t org_id = request->getParamAs<int64_t>("org_id", 0);

        Viewer viewer = getViewer(request);
        if (!viewer.valid()) {
            result->setErrno(NOT_LOGIN);
            break;
        }

        if (id) {
            DB::TaskInfo::ptr info;
            auto rt = TaskService::GetDetail(viewer, id, info);
            if (rt == TaskService::ViewResult::NotFound) {
                result->setErrno(TASK_NOT_FOUND);
                break;
            }
            if (rt == TaskService::ViewResult::AccessDenied) {
                result->setErrno(ACCESS_DENIED);
                break;
            }
            if (rt != TaskService::ViewResult::Ok) {
                result->setErrno(DB_OPERATION_FAILED);
                break;
            }
            Json::Value data;
            BuildTaskJson(data, info);
            result->setData(data);
            break;
        }

        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }

        RdListQueryRepository::Filter filter;
        filter.offset = static_cast<uint64_t>(page.offset());
        filter.limit = static_cast<uint64_t>(page.size);
        filter.assignee_id = request->getParamAs<int64_t>("assignee_id", 0);
        filter.search = request->getParam("search");
        std::string status_str = request->getParam("status");
        if (!status_str.empty()) {
            filter.status = StringToTaskStatus(status_str);
        }
        std::string priority_str = request->getParam("priority");
        if (!priority_str.empty()) {
            filter.priority = StringToPriority(priority_str);
        }

        std::vector<DB::TaskInfo::ptr> tasks;
        int64_t total = 0;
        if (!RdListService::ListTasks(viewer, org_id, filter, tasks, total)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value arr(Json::arrayValue);
        for (const auto& info : tasks) {
            Json::Value item;
            BuildTaskJson(item, info);
            arr.append(item);
        }
        FillPageData(result, page, total, arr);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

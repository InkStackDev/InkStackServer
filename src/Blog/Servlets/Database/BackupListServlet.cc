#include "BackupListServlet.hpp"

#include "../../Service/RecordService.hpp"
#include "../../Service/UserQueryService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

BackupListServlet::BackupListServlet()
    : BlogAdminServlet("BackupListServlet")
{
}

int32_t BackupListServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {

        std::string search = request->getParam("search");
        std::string type = request->getParam("type");
        std::string status = request->getParam("status");
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }

        std::vector<DB::BackupRecordInfo::ptr> list;
        int64_t total = 0;
        if (!BackupRecordService::List(
                list, total, search, type, status, static_cast<int32_t>(page.offset()), page.size)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value arr(Json::arrayValue);
        for (auto& info : list) {
            Json::Value item;
            item["id"] = info->getId();
            item["name"] = info->getName();
            item["type"] = info->getType();
            item["size"] = info->getSize();
            item["file_count"] = info->getFileCount();
            item["status"] = info->getStatus();
            item["created_at"] = info->getCreateTime();
            item["completed_at"] = info->getCompletedAt();
            UserQueryService::Brief creator;
            if (UserQueryService::GetUserBrief(info->getCreatedBy(), creator)) {
                item["created_by"] = creator.name;
            }
            item["description"] = info->getDescription();
            if (!info->getFilePath().empty()) {
                item["download_url"] = "/api/v1/admin/database/backups/" + std::to_string(info->getId()) + "/download";
            }
            arr.append(item);
        }

        FillPageData(result, page, total, arr);
        result->setErrno(SUCCESS);
    } while (0);
    response->setBody(result->toJsonString());
    return 0;
}

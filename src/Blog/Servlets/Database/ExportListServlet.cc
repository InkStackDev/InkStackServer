#include "ExportListServlet.hpp"

#include "../../Service/RecordService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

ExportListServlet::ExportListServlet()
    : BlogAdminServlet("ExportListServlet")
{
}

int32_t ExportListServlet::handle(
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

        std::vector<DB::ExportRecordInfo::ptr> list;
        int64_t total = 0;
        if (!ExportRecordService::List(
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
            std::string format = info->getFormat();
            if (format.empty())
                format = "json";
            item["format"] = format;
            item["size"] = info->getSize();
            item["record_count"] = info->getRecordCount();
            item["status"] = info->getStatus();
            item["created_at"] = info->getCreateTime();
            item["created_by"] = info->getCreatedBy();
            if (!info->getFilePath().empty()) {
                item["download_url"] = "/api/v1/admin/database/exports/" + std::to_string(info->getId()) + "/download";
            }
            arr.append(item);
        }

        FillPageData(result, page, total, arr);
        result->setErrno(SUCCESS);
    } while (0);
    response->setBody(result->toJsonString());
    return 0;
}

#include "MediaFolderListServlet.hpp"

#include "../../Service/MediaService.hpp"

#include <json/json.h>

MediaFolderListServlet::MediaFolderListServlet()
    : BlogAdminServlet("MediaFolderListServlet")
{
}

int32_t MediaFolderListServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        std::vector<MediaService::Folder> folders;
        auto code = MediaService::ListFolders(folders);
        if (code != MediaService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }
        Json::Value list(Json::arrayValue);
        for (const auto& folder : folders) {
            Json::Value item;
            item["id"] = folder.id;
            item["name"] = folder.name;
            item["path"] = folder.path;
            item["parent_id"] = folder.parent_id > 0 ? Json::Value(folder.parent_id) : Json::Value(Json::nullValue);
            item["file_count"] = folder.file_count;
            item["size"] = folder.size;
            item["created_at"] = folder.created_at;
            list.append(item);
        }
        result->set("list", list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

#include "BookmarkFolderListServlet.hpp"

#include "../../Service/BookmarkService.hpp"

#include <json/json.h>

BookmarkFolderListServlet::BookmarkFolderListServlet()
    : BlogLoginedServlet("BookmarkFolderListServlet")
{
}

int32_t BookmarkFolderListServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        int64_t uid = getUserId(request);
        if (!uid) {
            result->setErrno(NOT_LOGIN);
            break;
        }

        std::vector<BookmarkService::FolderSummary> folders;
        auto code = BookmarkService::ListFolders(uid, folders);
        if (code == BookmarkService::Code::DbError) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list(Json::arrayValue);
        for (const auto& folder : folders) {
            Json::Value item;
            item["id"] = static_cast<Json::Int64>(folder.id);
            item["name"] = folder.name;
            item["article_count"] = static_cast<Json::Int64>(folder.article_count);
            item["is_default"] = folder.is_default;
            list.append(item);
        }
        result->set("list", list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

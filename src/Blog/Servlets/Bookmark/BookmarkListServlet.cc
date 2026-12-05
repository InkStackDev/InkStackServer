#include "BookmarkListServlet.hpp"

#include "../../Service/BookmarkService.hpp"
#include "../../Util/Pagination.hpp"

#include <json/json.h>

BookmarkListServlet::BookmarkListServlet()
    : BlogLoginedServlet("BookmarkListServlet")
{
}

int32_t BookmarkListServlet::handle(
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

        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }

        int64_t folder_id = request->getParamAs<int64_t>("folder_id", 0);
        std::vector<BookmarkService::Item> items;
        int64_t total = 0;
        auto code = BookmarkService::ListBookmarks(uid, folder_id, page.offset(), page.size, items, total);
        if (code == BookmarkService::Code::NotFound) {
            result->setErrno(BOOKMARK_FOLDER_NOT_FOUND);
            break;
        }
        if (code != BookmarkService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list(Json::arrayValue);
        for (const auto& item : items) {
            Json::Value node;
            node["id"] = static_cast<Json::Int64>(item.id);
            node["title"] = item.title;
            node["summary"] = item.summary;
            node["author"] = item.author;
            node["category"] = item.category;
            Json::Value tags(Json::arrayValue);
            for (const auto& tag : item.tags) {
                tags.append(tag);
            }
            node["tags"] = tags;
            node["cover"] = item.cover;
            node["date"] = static_cast<Json::Int64>(item.date);
            node["views"] = static_cast<Json::Int64>(item.views);
            node["likes"] = static_cast<Json::Int64>(item.likes);
            node["bookmarked_at"] = static_cast<Json::Int64>(item.bookmarked_at);
            list.append(node);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

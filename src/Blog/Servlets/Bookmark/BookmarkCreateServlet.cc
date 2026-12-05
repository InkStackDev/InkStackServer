#include "BookmarkCreateServlet.hpp"

#include "../../Service/BookmarkService.hpp"
#include "../../Util/Util.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

BookmarkCreateServlet::BookmarkCreateServlet()
    : BlogLoginedServlet("BookmarkCreateServlet")
{
}

int32_t BookmarkCreateServlet::handle(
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

        Json::Value body;
        if (!chen::JsonUtil::FromString(body, request->getBody()) || !body.isObject()) {
            result->setErrno(PARAM_INVALID);
            break;
        }
        int64_t article_id = body.get("article_id", 0).asInt64();
        int64_t folder_id = body.get("folder_id", 0).asInt64();
        if (article_id <= 0 || folder_id < 0) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        auto code = BookmarkService::AddBookmark(uid, article_id, folder_id);
        if (code == BookmarkService::Code::NotFound) {
            result->setErrno(ARTICLE_NOT_FOUND);
            break;
        }
        if (code == BookmarkService::Code::Invalid) {
            result->setErrno(BOOKMARK_FOLDER_NOT_FOUND);
            break;
        }
        if (code != BookmarkService::Code::Ok) {
            result->setErrno(BOOKMARK_CREATE_FAILED);
            break;
        }
        result->set("is_bookmarked", true);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

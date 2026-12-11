#include "BookmarkMoveServlet.hpp"

#include "../../Service/BookmarkService.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

BookmarkMoveServlet::BookmarkMoveServlet()
    : BlogLoginedServlet("BookmarkMoveServlet")
{
}

int32_t BookmarkMoveServlet::handle(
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

        int64_t article_id = request->getParamAs<int64_t>("article_id", 0);
        Json::Value body;
        if (article_id <= 0 || !chen::JsonUtil::FromString(body, request->getBody()) || !body.isObject()
            || !body["from_folder_id"].isInt64() || !body["to_folder_id"].isInt64()) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        int64_t from_folder_id = body["from_folder_id"].asInt64();
        int64_t to_folder_id = body["to_folder_id"].asInt64();
        if (from_folder_id < 0 || to_folder_id < 0) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        int64_t moved = 0;
        auto code = BookmarkService::MoveBookmark(uid, article_id, from_folder_id, to_folder_id, moved);
        if (code == BookmarkService::Code::NotFound) {
            result->setErrno(BOOKMARK_NOT_FOUND);
            break;
        }
        if (code == BookmarkService::Code::Invalid) {
            result->setErrno(BOOKMARK_FOLDER_NOT_FOUND);
            break;
        }
        if (code != BookmarkService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        result->set("article_id", article_id);
        result->set("from_folder_id", from_folder_id);
        result->set("folder_id", to_folder_id);
        result->set("moved", moved);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

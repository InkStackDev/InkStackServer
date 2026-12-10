#include "BookmarkFolderUpdateServlet.hpp"

#include "../../Service/BookmarkService.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

BookmarkFolderUpdateServlet::BookmarkFolderUpdateServlet()
    : BlogLoginedServlet("BookmarkFolderUpdateServlet")
{
}

int32_t BookmarkFolderUpdateServlet::handle(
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

        int64_t folder_id = request->getParamAs<int64_t>("folder_id", 0);
        Json::Value body;
        if (folder_id <= 0 || !chen::JsonUtil::FromString(body, request->getBody()) || !body.isObject()
            || !body["name"].isString()) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        BookmarkService::FolderSummary folder;
        auto code = BookmarkService::RenameFolder(uid, folder_id, body["name"].asString(), folder);
        if (code == BookmarkService::Code::NotFound) {
            result->setErrno(BOOKMARK_FOLDER_NOT_FOUND);
            break;
        }
        if (code == BookmarkService::Code::NameInvalid) {
            result->setErrno(BOOKMARK_FOLDER_NAME_INVALID);
            break;
        }
        if (code == BookmarkService::Code::NameExists) {
            result->setErrno(BOOKMARK_FOLDER_NAME_EXISTS);
            break;
        }
        if (code != BookmarkService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        result->set("id", folder.id);
        result->set("name", folder.name);
        result->set("article_count", folder.article_count);
        result->set("is_default", folder.is_default);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

#include "BookmarkFolderDeleteServlet.hpp"

#include "../../Service/BookmarkService.hpp"

BookmarkFolderDeleteServlet::BookmarkFolderDeleteServlet()
    : BlogLoginedServlet("BookmarkFolderDeleteServlet")
{
}

int32_t BookmarkFolderDeleteServlet::handle(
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
        if (folder_id <= 0) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        int64_t moved = 0;
        auto code = BookmarkService::DeleteFolder(uid, folder_id, moved);
        if (code == BookmarkService::Code::NotFound) {
            result->setErrno(BOOKMARK_FOLDER_NOT_FOUND);
            break;
        }
        if (code != BookmarkService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        result->set("deleted", 1);
        result->set("moved_bookmarks", moved);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

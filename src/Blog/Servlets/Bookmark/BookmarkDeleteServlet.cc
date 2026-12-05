#include "BookmarkDeleteServlet.hpp"

#include "../../Service/BookmarkService.hpp"

BookmarkDeleteServlet::BookmarkDeleteServlet()
    : BlogLoginedServlet("BookmarkDeleteServlet")
{
}

int32_t BookmarkDeleteServlet::handle(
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
        int64_t folder_id = request->getParamAs<int64_t>("folder_id", 0);
        if (article_id <= 0 || folder_id < 0) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        int removed = 0;
        auto code = BookmarkService::RemoveBookmark(uid, article_id, folder_id, removed);
        if (code == BookmarkService::Code::NotFound) {
            result->setErrno(BOOKMARK_NOT_FOUND);
            break;
        }
        if (code != BookmarkService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }
        result->set("removed", removed);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

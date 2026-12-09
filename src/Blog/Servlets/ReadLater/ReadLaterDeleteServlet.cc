#include "ReadLaterDeleteServlet.hpp"

#include "../../Service/ReadLaterService.hpp"

ReadLaterDeleteServlet::ReadLaterDeleteServlet()
    : BlogLoginedServlet("ReadLaterDeleteServlet")
{
}

int32_t ReadLaterDeleteServlet::handle(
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
        if (article_id <= 0) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        int removed = 0;
        auto code = ReadLaterService::Remove(uid, article_id, removed);
        if (code == ReadLaterService::Code::NotFound) {
            result->setErrno(READ_LATER_NOT_FOUND);
            break;
        }
        if (code != ReadLaterService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }
        result->set("removed", removed);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

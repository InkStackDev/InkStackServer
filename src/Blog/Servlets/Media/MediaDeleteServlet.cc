#include "MediaDeleteServlet.hpp"

#include "../../Service/MediaService.hpp"

MediaDeleteServlet::MediaDeleteServlet()
    : BlogAdminServlet("MediaDeleteServlet")
{
}

int32_t MediaDeleteServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        int64_t media_id = request->getParamAs<int64_t>("media_id", 0);
        if (media_id <= 0) {
            result->setErrno(PARAM_INVALID);
            break;
        }
        int deleted = 0;
        auto code = MediaService::Delete(media_id, deleted);
        if (code == MediaService::Code::NotFound) {
            result->setErrno(MEDIA_NOT_FOUND);
            break;
        }
        if (code != MediaService::Code::Ok) {
            result->setErrno(MEDIA_DELETE_FAILED);
            break;
        }
        result->set("deleted", deleted);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

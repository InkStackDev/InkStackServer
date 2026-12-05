#include "MediaBatchDeleteServlet.hpp"

#include "../../Service/MediaService.hpp"

#include <Chen/Util/StringUtil.hpp>
#include <Chen/Util/TypeUtil.hpp>

MediaBatchDeleteServlet::MediaBatchDeleteServlet()
    : BlogAdminServlet("MediaBatchDeleteServlet")
{
}

int32_t MediaBatchDeleteServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        const std::string raw = request->getParam("ids");
        if (raw.empty()) {
            result->setErrno(PARAM_MISSING);
            break;
        }
        std::vector<int64_t> ids;
        for (const auto& part : chen::StringUtil::Split(raw, ',')) {
            auto value = chen::TypeUtil::Atoi(chen::StringUtil::Trim(part));
            if (value > 0) {
                ids.push_back(value);
            }
        }
        if (ids.empty()) {
            result->setErrno(PARAM_INVALID);
            break;
        }
        if (ids.size() > 100) {
            result->setErrno(MEDIA_BATCH_TOO_LARGE);
            break;
        }
        int deleted = 0;
        auto code = MediaService::BatchDelete(ids, deleted);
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

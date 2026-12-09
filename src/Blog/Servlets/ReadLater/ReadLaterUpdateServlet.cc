#include "ReadLaterUpdateServlet.hpp"

#include "../../Service/ReadLaterService.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

ReadLaterUpdateServlet::ReadLaterUpdateServlet()
    : BlogLoginedServlet("ReadLaterUpdateServlet")
{
}

int32_t ReadLaterUpdateServlet::handle(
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
            || !body.isMember("is_read")) {
            result->setErrno(PARAM_INVALID);
            break;
        }
        bool is_read = body["is_read"].asBool();

        auto code = ReadLaterService::SetRead(uid, article_id, is_read);
        if (code == ReadLaterService::Code::NotFound) {
            result->setErrno(READ_LATER_NOT_FOUND);
            break;
        }
        if (code != ReadLaterService::Code::Ok) {
            result->setErrno(READ_LATER_UPDATE_FAILED);
            break;
        }
        result->set("article_id", article_id);
        result->set("is_read", is_read);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

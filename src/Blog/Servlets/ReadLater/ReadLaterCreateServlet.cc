#include "ReadLaterCreateServlet.hpp"

#include "../../Service/ReadLaterService.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

ReadLaterCreateServlet::ReadLaterCreateServlet()
    : BlogLoginedServlet("ReadLaterCreateServlet")
{
}

int32_t ReadLaterCreateServlet::handle(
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
        if (article_id <= 0) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        bool is_read_later = false;
        auto code = ReadLaterService::Add(uid, article_id, is_read_later);
        if (code == ReadLaterService::Code::NotFound) {
            result->setErrno(ARTICLE_NOT_FOUND);
            break;
        }
        if (code != ReadLaterService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }
        result->set("is_read_later", is_read_later);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

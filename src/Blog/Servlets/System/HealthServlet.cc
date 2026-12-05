#include "HealthServlet.hpp"

#include <cstring>

#include <json/json.h>

#include <Chen/DB/Redis.hpp>
#include <Chen/Http/Http.hpp>

#include "../../Config/AppConfig.hpp"
#include "../../Util/Util.hpp"

HealthzServlet::HealthzServlet()
    : BlogServlet("HealthzServlet")
{
}

int32_t HealthzServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    result->set("status", "ok");
    result->set("service", "blog");
    response->setBody(result->toJsonString());
    return 0;
}

ReadyzServlet::ReadyzServlet()
    : BlogServlet("ReadyzServlet")
{
}

static bool RedisReady()
{
    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "ping");
    return rpy && rpy->type == REDIS_REPLY_STATUS && rpy->str && rpy->len == 4 && std::memcmp(rpy->str, "PONG", 4) == 0;
}

static bool MysqlReady()
{
    auto db = GetDB();
    if (!db) {
        return false;
    }
    return db->query("SELECT 1") != nullptr;
}

int32_t ReadyzServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    bool redis_ok = RedisReady();
    bool mysql_ok = MysqlReady();
    bool ready = redis_ok && mysql_ok;

    Json::Value checks(Json::objectValue);
    checks["redis"] = redis_ok;
    checks["mysql"] = mysql_ok;

    result->set("status", ready ? "ready" : "not_ready");
    result->set("service", "blog");
    result->set("checks", checks);
    if (!ready) {
        response->setStatus(chen::http::HttpStatus::SERVICE_UNAVAILABLE);
    }
    response->setBody(result->toJsonString());
    return 0;
}

#include <Chen/Config/Config.hpp>
#include <Chen/DB/Redis.hpp>
#include <Chen/Http/WSServer.hpp>
#include <Chen/Http/WSServlet.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/EncryptorUtil.hpp>
#include <Chen/Util/JsonUtil.hpp>
#include <Chen/Util/TimeUtil.hpp>
#include <Chen/Util/TypeUtil.hpp>

#include "../ErrorCodes.hpp"

#include <mutex>
#include <set>
#include <string>
#include <unordered_map>

static chen::Logger::ptr logger = LOG_ROOT();

static chen::ConfigVar<std::string>::ptr g_gateway_redis_name =
    chen::Config::Lookup("redis.name", std::string("blog"), "Gateway Redis connection pool name");

std::string GatewayRedisName()
{
    return g_gateway_redis_name->getValue();
}

struct GatewayConnection {
    int64_t uid = 0;
    std::string device_id;
};

/**
 * @brief 网关进程内的连接表
 * @details 目前只用于连接去重、心跳和在线人数；跨实例 presence 后续通过 Redis/Hub 同步。
 */
class GatewayConnectionRegistry {
public:
    bool add(
        int64_t uid,
        const std::string& device_id,
        const chen::http::WSSession::ptr& session,
        chen::http::WSSession::ptr& replaced)
    {
        if (!uid || device_id.empty() || !session) {
            return false;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        const std::string key = std::to_string(uid) + ":" + device_id;
        auto old = devices_.find(key);
        if (old != devices_.end() && old->second != session) {
            replaced = old->second;
            connections_.erase(replaced.get());
        }

        devices_[key] = session;
        connections_[session.get()] = GatewayConnection{uid, device_id};
        return true;
    }

    void remove(const chen::http::WSSession::ptr& session)
    {
        if (!session) {
            return;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        auto it = connections_.find(session.get());
        if (it == connections_.end()) {
            return;
        }

        const std::string key = std::to_string(it->second.uid) + ":" + it->second.device_id;
        auto dev = devices_.find(key);
        if (dev != devices_.end() && dev->second == session) {
            devices_.erase(dev);
        }
        connections_.erase(it);
    }

    bool get(const chen::http::WSSession::ptr& session, int64_t& uid, std::string& device_id) const
    {
        if (!session) {
            return false;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        auto it = connections_.find(session.get());
        if (it == connections_.end()) {
            return false;
        }
        uid = it->second.uid;
        device_id = it->second.device_id;
        return true;
    }

    size_t onlineUsers() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::set<int64_t> users;
        for (const auto& item : connections_) {
            users.insert(item.second.uid);
        }
        return users.size();
    }

private:
    mutable std::mutex mutex_;
    std::unordered_map<chen::http::WSSession*, GatewayConnection> connections_;
    std::unordered_map<std::string, chen::http::WSSession::ptr> devices_;
};

static GatewayConnectionRegistry g_connections;

static bool ResolveSession(const std::string& session_id, int64_t& uid)
{
    if (session_id.empty()) {
        return false;
    }

    const std::string hash = chen::EncryptorUtil::SHA256(session_id);
    auto reply = chen::RedisUtil::Cmd(g_gateway_redis_name->getValue(), "hgetall auth:sess:%s", hash.c_str());
    if (!reply || reply->type != REDIS_REPLY_ARRAY) {
        return false;
    }

    int64_t expires_at = 0;
    for (size_t i = 0; i + 1 < reply->elements; i += 2) {
        const redisReply* key = reply->element[i];
        const redisReply* val = reply->element[i + 1];
        if (!key || !key->str || !val || !val->str) {
            continue;
        }
        const std::string field(key->str, key->len);
        const std::string value(val->str, val->len);
        if (field == "uid") {
            uid = chen::TypeUtil::Atoi(value);
        } else if (field == "expires_at") {
            expires_at = chen::TypeUtil::Atoi(value);
        }
    }

    if (uid <= 0) {
        return false;
    }
    if (expires_at > 0 && expires_at <= chen::TimeUtil::GetCurrentSec()) {
        return false;
    }
    return true;
}

static void SendFrame(const chen::http::WSSession::ptr& session, const std::string& message)
{
    if (!session || !session->isConnected()) {
        return;
    }
    session->sendMessage(message);
}

static void SendError(const chen::http::WSSession::ptr& session, int32_t errno_, const std::string& errstr)
{
    Json::Value error;
    error["channel"] = "system";
    error["type"] = "error";
    error["errno"] = errno_;
    error["errstr"] = errstr;
    SendFrame(session, chen::JsonUtil::ToString(error));
}

class GatewayWsServlet : public chen::http::WSServlet {
public:
    GatewayWsServlet()
        : WSServlet("GatewayWS")
    {
    }

    int32_t onConnect(chen::http::HttpRequest::ptr header, chen::http::WSSession::ptr session) override
    {
        if (!header || !session) {
            return -1;
        }

        const std::string session_id = header->getCookie("SESSIONID");
        int64_t uid = 0;
        if (!ResolveSession(session_id, uid)) {
            INFO(logger) << "[GatewayWS] onConnect rejected: invalid session";
            SendError(session, NOT_LOGIN, "Please login first");
            return -1;
        }

        const std::string device_id = chen::EncryptorUtil::SHA256(session_id);
        chen::http::WSSession::ptr replaced;
        if (!g_connections.add(uid, device_id, session, replaced)) {
            SendError(session, INTERNAL_ERROR, "Gateway connection rejected");
            return -1;
        }

        if (replaced && replaced != session) {
            Json::Value frame;
            frame["channel"] = "system";
            frame["type"] = "replaced";
            frame["reason"] = "connected_elsewhere";
            SendFrame(replaced, chen::JsonUtil::ToString(frame));
        }

        Json::Value connected;
        connected["channel"] = "system";
        connected["type"] = "connected";
        connected["uid"] = uid;
        connected["device_id"] = device_id;
        connected["online_users"] = static_cast<Json::Int64>(g_connections.onlineUsers());
        SendFrame(session, chen::JsonUtil::ToString(connected));

        INFO(logger) << "[GatewayWS] onConnect OK: uid=" << uid << " device=" << device_id.substr(0, 12);
        return 0;
    }

    int32_t onClose(chen::http::HttpRequest::ptr, chen::http::WSSession::ptr session) override
    {
        g_connections.remove(session);
        return 0;
    }

    int32_t handle(
        chen::http::HttpRequest::ptr header,
        chen::http::WSFrameMessage::ptr msg,
        chen::http::WSSession::ptr session) override
    {
        if (!header || !msg || !session) {
            return -1;
        }

        int64_t uid = 0;
        std::string device_id;
        if (!g_connections.get(session, uid, device_id)) {
            SendError(session, NOT_LOGIN, "Not logged in");
            return -1;
        }

        if (msg->getData() == "ping") {
            SendFrame(session, "pong");
            return 0;
        }

        Json::Value root;
        if (!chen::JsonUtil::FromString(root, msg->getData()) || !root.isObject()) {
            SendError(session, PARAM_INVALID, "Invalid frame");
            return 0;
        }

        const std::string type = root.get("type", "").asString();
        if (type == "ping") {
            Json::Value pong;
            pong["channel"] = "system";
            pong["type"] = "pong";
            SendFrame(session, chen::JsonUtil::ToString(pong));
            return 0;
        }

        // 聊天/已读帧要在 Gateway 通过 Hub RPC 调业务进程，接入前明确拒绝，避免被误认为已处理。
        SendError(session, PARAM_INVALID, "Gateway chat is not enabled yet");
        return 0;
    }
};

void InstallGatewayWsServlet(chen::http::WSServer::ptr server)
{
    if (!server) {
        return;
    }

    chen::http::ServletDispatch::ptr dispatch = server->getWSServletDispatch();
    if (!dispatch) {
        ERROR(logger) << "GatewayWsServlet: null WS servlet dispatch";
        return;
    }

    dispatch->addServlet("/ws/v1/session", std::make_shared<GatewayWsServlet>());
    INFO(logger) << "GatewayWsServlet installed at /ws/v1/session";
}

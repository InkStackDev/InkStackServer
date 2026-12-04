#include <Chen/Config/Config.hpp>
#include <Chen/DB/Redis.hpp>
#include <Chen/Http/WSServer.hpp>
#include <Chen/Http/WSServlet.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/EncryptorUtil.hpp>
#include <Chen/Util/JsonUtil.hpp>
#include <Chen/Util/TimeUtil.hpp>
#include <Chen/Util/TypeUtil.hpp>

#include "../Common/ErrorCodes.hpp"
#include "../Common/JsonGuard.hpp"
#include "../Common/RpcConfig.hpp"
#include "GatewayChatClient.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

static chen::Logger::ptr logger = LOG_ROOT();
static std::atomic<uint64_t> s_ws_rx_bytes{0};
static std::atomic<uint64_t> s_ws_tx_bytes{0};

int64_t GatewayWsRxBytes()
{
    return static_cast<int64_t>(s_ws_rx_bytes.load(std::memory_order_relaxed));
}

int64_t GatewayWsTxBytes()
{
    return static_cast<int64_t>(s_ws_tx_bytes.load(std::memory_order_relaxed));
}

static void SendText(const chen::http::WSSession::ptr& session, const std::string& message)
{
    if (!session) {
        return;
    }
    s_ws_tx_bytes.fetch_add(message.size(), std::memory_order_relaxed);
    session->sendMessage(message);
}

static chen::ConfigVar<std::string>::ptr g_gateway_redis_name =
    chen::Config::Lookup("redis.name", std::string("blog"), "Gateway Redis connection pool name");

std::string GatewayRedisName()
{
    return g_gateway_redis_name->getValue();
}

struct GatewayConnection {
    int64_t uid = 0;
    std::string device_id;
    chen::http::WSSession::ptr session;
};

/**
 * @brief 网关进程内的连接表
 * @details 目前只用于连接去重、心跳和在线人数；跨实例 presence 后续通过 Redis/Hub 同步。
 */
static std::string PresenceUserKey(int64_t uid)
{
    return "ws:user:" + std::to_string(uid);
}

static std::string PresenceDeviceKey(const std::string& device_id)
{
    return "ws:device:" + device_id;
}

static uint32_t PresenceGatewayPeerId()
{
    return GetRpcConf().bus_id.peerId();
}

static void PresenceAdd(int64_t uid, const std::string& device_id)
{
    if (uid <= 0 || device_id.empty()) {
        return;
    }
    const std::string member = std::to_string(uid) + ":" + device_id;
    const uint32_t peer_id = PresenceGatewayPeerId();
    chen::RedisUtil::Cmd(
        g_gateway_redis_name->getValue(), "setex %s 120 gateway", PresenceDeviceKey(device_id).c_str());
    chen::RedisUtil::Cmd(g_gateway_redis_name->getValue(), "setex ws:gateway:%u 120 1", peer_id);
    chen::RedisUtil::Cmd(
        g_gateway_redis_name->getValue(), "sadd ws:user:%lld %s", static_cast<long long>(uid), member.c_str());
    chen::RedisUtil::Cmd(g_gateway_redis_name->getValue(), "sadd ws:online:users %lld", static_cast<long long>(uid));
    chen::RedisUtil::Cmd(
        g_gateway_redis_name->getValue(), "sadd ws:online:devices %s", device_id.c_str());
    chen::RedisUtil::Cmd(
        g_gateway_redis_name->getValue(), "sadd ws:owner:%lld %u", static_cast<long long>(uid), peer_id);
}

static bool PresenceUserOnline(int64_t uid);

static void PresenceRemove(int64_t uid, const std::string& device_id, bool remove_owner)
{
    if (uid <= 0 || device_id.empty()) {
        return;
    }
    const std::string member = std::to_string(uid) + ":" + device_id;
    chen::RedisUtil::Cmd(
        g_gateway_redis_name->getValue(), "srem ws:user:%lld %s", static_cast<long long>(uid), member.c_str());
    chen::RedisUtil::Cmd(g_gateway_redis_name->getValue(), "del %s", PresenceDeviceKey(device_id).c_str());
    chen::RedisUtil::Cmd(
        g_gateway_redis_name->getValue(), "srem ws:online:devices %s", device_id.c_str());

    if (!PresenceUserOnline(uid)) {
        chen::RedisUtil::Cmd(
            g_gateway_redis_name->getValue(), "srem ws:online:users %lld", static_cast<long long>(uid));
    }
    if (remove_owner) {
        chen::RedisUtil::Cmd(
            g_gateway_redis_name->getValue(), "srem ws:owner:%lld %u", static_cast<long long>(uid),
            PresenceGatewayPeerId());
    }
}

static bool PresenceUserOnline(int64_t uid)
{
    if (uid <= 0) {
        return false;
    }
    auto reply =
        chen::RedisUtil::Cmd(g_gateway_redis_name->getValue(), "smembers ws:user:%lld", static_cast<long long>(uid));
    if (!reply || reply->type != REDIS_REPLY_ARRAY) {
        return false;
    }
    for (size_t i = 0; i < reply->elements; ++i) {
        const auto* item = reply->element[i];
        if (!item || !item->str) {
            continue;
        }
        const std::string member = item->str;
        const auto pos = member.find(':');
        if (pos == std::string::npos) {
            continue;
        }
        const std::string device_id = member.substr(pos + 1);
        auto exists =
            chen::RedisUtil::Cmd(g_gateway_redis_name->getValue(), "exists %s", PresenceDeviceKey(device_id).c_str());
        if (exists && exists->type == REDIS_REPLY_INTEGER && exists->integer > 0) {
            return true;
        }
        chen::RedisUtil::Cmd(
            g_gateway_redis_name->getValue(), "srem ws:user:%lld %s", static_cast<long long>(uid), member.c_str());
    }
    return false;
}

/**
 * @brief 网关进程内的连接表，并同步 Redis presence
 * @details 本进程负责实际连接；Redis 只保存跨实例可见的在线状态。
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

        {
            std::lock_guard<std::mutex> lock(mutex_);
            const std::string key = std::to_string(uid) + ":" + device_id;
            auto old = devices_.find(key);
            if (old != devices_.end() && old->second != session) {
                replaced = old->second;
                connections_.erase(replaced.get());
            }

            devices_[key] = session;
            connections_[session.get()] = GatewayConnection{uid, device_id, session};
        }

        PresenceAdd(uid, device_id);
        return true;
    }

    bool remove(const chen::http::WSSession::ptr& session)
    {
        if (!session) {
            return false;
        }

        int64_t uid = 0;
        std::string device_id;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = connections_.find(session.get());
            if (it == connections_.end()) {
                return false;
            }

            uid = it->second.uid;
            device_id = it->second.device_id;
            const std::string key = std::to_string(uid) + ":" + device_id;
            auto dev = devices_.find(key);
            if (dev != devices_.end() && dev->second == session) {
                devices_.erase(dev);
            }
            connections_.erase(it);
        }

        PresenceRemove(uid, device_id, !isUserOnline(uid));
        return true;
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

    size_t connectionCount() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return connections_.size();
    }

    size_t deviceCount() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return devices_.size();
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

    size_t refreshPresence()
    {
        std::vector<std::pair<int64_t, std::string>> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            targets.reserve(connections_.size());
            for (const auto& item : connections_) {
                targets.emplace_back(item.second.uid, item.second.device_id);
            }
        }
        for (const auto& item : targets) {
            PresenceAdd(item.first, item.second);
        }
        return targets.size();
    }

    bool isUserOnline(int64_t uid) const
    {
        if (uid <= 0) {
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& item : connections_) {
            if (item.second.uid == uid) {
                return true;
            }
        }
        return false;
    }

    bool isDeviceOnline(const std::string& device_id) const
    {
        if (device_id.empty()) {
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        return std::any_of(connections_.begin(), connections_.end(), [&device_id](const auto& item) {
            return item.second.device_id == device_id;
        });
    }

    size_t sendToUser(int64_t uid, const std::string& message)
    {
        if (uid <= 0) {
            return 0;
        }

        std::vector<chen::http::WSSession::ptr> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& item : connections_) {
                if (item.second.uid == uid) {
                    targets.push_back(item.second.session);
                }
            }
        }

        size_t sent = 0;
        for (const auto& session : targets) {
            if (session && session->isConnected()) {
                SendText(session, message);
                ++sent;
            }
        }
        return sent;
    }

    size_t sendToDevice(const std::string& device_id, const std::string& message)
    {
        if (device_id.empty()) {
            return 0;
        }

        chen::http::WSSession::ptr target;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& item : connections_) {
                if (item.second.device_id == device_id) {
                    target = item.second.session;
                    break;
                }
            }
        }

        if (target && target->isConnected()) {
            SendText(target, message);
            return 1;
        }
        return 0;
    }

    size_t broadcast(const std::string& message)
    {
        std::vector<chen::http::WSSession::ptr> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            targets.reserve(connections_.size());
            for (const auto& item : connections_) {
                targets.push_back(item.second.session);
            }
        }

        size_t sent = 0;
        for (const auto& session : targets) {
            if (session && session->isConnected()) {
                SendText(session, message);
                ++sent;
            }
        }
        return sent;
    }

    size_t closeUser(int64_t uid, const std::string& message)
    {
        if (uid <= 0) {
            return 0;
        }

        std::vector<GatewayConnection> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto it = connections_.begin(); it != connections_.end();) {
                if (it->second.uid != uid) {
                    ++it;
                    continue;
                }
                targets.push_back(it->second);
                const std::string key = std::to_string(it->second.uid) + ":" + it->second.device_id;
                devices_.erase(key);
                it = connections_.erase(it);
            }
        }

        for (const auto& conn : targets) {
            CloseConnection(conn.session, message);
            PresenceRemove(conn.uid, conn.device_id, true);
        }
        return targets.size();
    }

    size_t closeDevice(const std::string& device_id, const std::string& message)
    {
        if (device_id.empty()) {
            return 0;
        }

        std::vector<GatewayConnection> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (auto it = connections_.begin(); it != connections_.end();) {
                if (it->second.device_id != device_id) {
                    ++it;
                    continue;
                }
                targets.push_back(it->second);
                const std::string key = std::to_string(it->second.uid) + ":" + it->second.device_id;
                devices_.erase(key);
                it = connections_.erase(it);
            }
        }

        for (const auto& conn : targets) {
            CloseConnection(conn.session, message);
            PresenceRemove(conn.uid, conn.device_id, !isUserOnline(conn.uid));
        }
        return targets.size();
    }

    size_t closeAll(const std::string& message)
    {
        std::vector<GatewayConnection> targets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            targets.reserve(connections_.size());
            for (const auto& item : connections_) {
                targets.push_back(item.second);
            }
            connections_.clear();
            devices_.clear();
        }

        for (const auto& conn : targets) {
            CloseConnection(conn.session, message);
            PresenceRemove(conn.uid, conn.device_id, true);
        }
        return targets.size();
    }

private:
    static void CloseConnection(const chen::http::WSSession::ptr& session, const std::string& message)
    {
        if (!session) {
            return;
        }
        if (!message.empty() && session->isConnected()) {
            SendText(session, message);
        }
        session->close();
    }

    mutable std::mutex mutex_;
    std::unordered_map<chen::http::WSSession*, GatewayConnection> connections_;
    std::unordered_map<std::string, chen::http::WSSession::ptr> devices_;
};

static GatewayConnectionRegistry g_connections;

int64_t GatewayConnectionCount()
{
    return static_cast<int64_t>(g_connections.connectionCount());
}

int64_t GatewayDeviceCount()
{
    return static_cast<int64_t>(g_connections.deviceCount());
}

int64_t GatewayOnlineUserCount()
{
    auto reply = chen::RedisUtil::Cmd(g_gateway_redis_name->getValue(), "smembers ws:online:users");
    if (reply && reply->type == REDIS_REPLY_ARRAY) {
        int64_t count = 0;
        for (size_t i = 0; i < reply->elements; ++i) {
            const auto* item = reply->element[i];
            if (!item || !item->str) {
                continue;
            }
            const int64_t uid = std::strtoll(item->str, nullptr, 10);
            if (PresenceUserOnline(uid)) {
                ++count;
            } else {
                chen::RedisUtil::Cmd(
                    g_gateway_redis_name->getValue(), "srem ws:online:users %lld", static_cast<long long>(uid));
            }
        }
        return count;
    }
    return static_cast<int64_t>(g_connections.onlineUsers());
}

bool GatewayIsUserOnline(int64_t uid)
{
    if (PresenceUserOnline(uid)) {
        return true;
    }
    return g_connections.isUserOnline(uid);
}

size_t GatewaySendToUser(int64_t uid, const std::string& message)
{
    return g_connections.sendToUser(uid, message);
}

size_t GatewaySendToDevice(const std::string& device_id, const std::string& message)
{
    return g_connections.sendToDevice(device_id, message);
}

size_t GatewayBroadcast(const std::string& message)
{
    return g_connections.broadcast(message);
}

size_t GatewayCloseUser(int64_t uid, const std::string& message)
{
    return g_connections.closeUser(uid, message);
}

size_t GatewayCloseDevice(const std::string& device_id, const std::string& message)
{
    return g_connections.closeDevice(device_id, message);
}

void GatewayCloseAll(const std::string& message)
{
    g_connections.closeAll(message);
}

void GatewayBroadcastPresence()
{
    Json::Value presence;
    presence["channel"] = "presence";
    presence["type"] = "online_count";
    presence["count"] = static_cast<Json::Int64>(GatewayOnlineUserCount());
    g_connections.broadcast(chen::JsonUtil::ToString(presence));
}

void GatewayRefreshPresence()
{
    g_connections.refreshPresence();
}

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
    SendText(session, message);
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

static void SendChatError(
    const chen::http::WSSession::ptr& session,
    int32_t errno_,
    const std::string& errstr,
    const std::string& client_id)
{
    Json::Value error;
    error["channel"] = "chat";
    error["type"] = "send_error";
    if (!client_id.empty()) {
        error["client_id"] = client_id;
    }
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
            replaced->close();
        }

        Json::Value connected;
        connected["channel"] = "system";
        connected["type"] = "connected";
        connected["uid"] = uid;
        connected["device_id"] = device_id;
        connected["online_users"] = static_cast<Json::Int64>(GatewayOnlineUserCount());
        SendFrame(session, chen::JsonUtil::ToString(connected));

        GatewayBroadcastPresence();
        INFO(logger) << "[GatewayWS] onConnect OK: uid=" << uid << " device=" << device_id.substr(0, 12);
        return 0;
    }

    int32_t onClose(chen::http::HttpRequest::ptr, chen::http::WSSession::ptr session) override
    {
        if (g_connections.remove(session)) {
            GatewayBroadcastPresence();
        }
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

        s_ws_rx_bytes.fetch_add(msg->getData().size(), std::memory_order_relaxed);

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

        const std::string& frame = msg->getData();
        if (frame.size() > kMaxJsonBodyBytes || !IsJsonNestingSafe(frame)) {
            SendError(session, PARAM_INVALID, "Invalid frame");
            return 0;
        }

        Json::Value root;
        if (!chen::JsonUtil::FromString(root, frame) || !root.isObject()) {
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

        if (type == "send") {
            const std::string client_id = root.get("client_id", "").asString();
            const int64_t conversation_id = root.get("conversation_id", 0).asInt64();
            const std::string text = root.get("text", "").asString();

            tagChatSendRsp rsp{};
            if (!GatewayChatSend(uid, conversation_id, client_id, text, rsp)) {
                SendChatError(session, MESSAGE_SEND_FAILED, "Chat service unavailable", client_id);
                return 0;
            }
            if (rsp.Code != 0) {
                SendChatError(session, rsp.Code, rsp.ErrMsg, client_id);
                return 0;
            }

            const bool recipient_online = rsp.RecipientOnline || GatewayIsUserOnline(rsp.PeerId);

            Json::Value message;
            message["id"] = static_cast<Json::Int64>(rsp.MessageId);
            message["from_me"] = true;
            message["text"] = rsp.MessageText;
            message["create_time"] = static_cast<Json::Int64>(rsp.MessageCreateTime);

            Json::Value ack;
            ack["channel"] = "chat";
            ack["type"] = "message_ack";
            ack["client_id"] = client_id;
            ack["conversation_id"] = static_cast<Json::Int64>(rsp.ConversationId);
            ack["message"] = message;
            ack["recipient_online"] = recipient_online;
            SendFrame(session, chen::JsonUtil::ToString(ack));

            return 0;
        }

        if (type == "read") {
            const std::string client_id = root.get("client_id", "").asString();
            const int64_t conversation_id = root.get("conversation_id", 0).asInt64();

            tagChatReadRsp rsp{};
            if (!GatewayChatRead(uid, conversation_id, rsp)) {
                SendChatError(session, MESSAGE_SEND_FAILED, "Chat service unavailable", client_id);
                return 0;
            }
            if (rsp.Code != 0) {
                SendChatError(session, rsp.Code, rsp.ErrMsg, client_id);
                return 0;
            }

            return 0;
        }

        SendError(session, PARAM_INVALID, "Unsupported frame type");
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

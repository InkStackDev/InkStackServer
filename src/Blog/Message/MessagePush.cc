#include "MessagePush.hpp"

#include "../../Common/HubClient.hpp"
#include "../../Common/RpcConfig.hpp"
#include "../Config/AppConfig.hpp"

#include <Chen/DB/Redis.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Rpc/RpcClient.hpp>
#include <Chen/Util/JsonUtil.hpp>

#include <json/json.h>

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <vector>

#include "protocol_gw_chat.h" // IWYU pragma: keep

static chen::Logger::ptr logger = LOG_ROOT();

static uint32_t GatewayFuncId()
{
    const uint32_t group = GetRpcConf().bus_id.group;
    return ((group ? group : 1) << 8) | 4;
}

static std::string BuildChannelMessage(const std::string& message, const std::string& channel)
{
    if (message.empty() || channel.empty()) {
        return message;
    }

    Json::Value root;
    if (!chen::JsonUtil::FromString(root, message) || !root.isObject()) {
        return message;
    }
    root["channel"] = channel;
    return chen::JsonUtil::ToString(root);
}

template <typename T>
static bool NotifyGateway(uint32_t cmd, const T& request)
{
    auto client = HubClient::Get();
    if (!client || !client->isConnected()) {
        WARN(logger) << "gateway push skipped: hub not connected, cmd=" << cmd;
        return false;
    }

    chen::rpc::RpcRouting routing;
    routing.method = chen::rpc::RoutingMethod::BROADCAST;
    routing.func_id = GatewayFuncId();
    try {
        return client->notifyRouted(routing, cmd, request);
    } catch (const std::exception& e) {
        WARN(logger) << "gateway push failed: cmd=" << cmd << " err=" << e.what();
        return false;
    }
}

static std::vector<uint32_t> GatewayOwners(int64_t user_id)
{
    std::vector<uint32_t> owners;
    auto reply = chen::RedisUtil::Cmd(GetRedisPoolName(), "smembers ws:owner:%lld", static_cast<long long>(user_id));
    if (!reply || reply->type != REDIS_REPLY_ARRAY) {
        return owners;
    }
    for (size_t i = 0; i < reply->elements; ++i) {
        const auto* item = reply->element[i];
        if (!item || !item->str) {
            continue;
        }
        const uint32_t peer_id = static_cast<uint32_t>(std::strtoul(item->str, nullptr, 10));
        if (peer_id == 0) {
            continue;
        }
        auto alive = chen::RedisUtil::Cmd(GetRedisPoolName(), "exists ws:gateway:%u", peer_id);
        if (!alive || alive->type != REDIS_REPLY_INTEGER || alive->integer <= 0) {
            chen::RedisUtil::Cmd(GetRedisPoolName(), "srem ws:owner:%lld %u", static_cast<long long>(user_id), peer_id);
            continue;
        }
        if (std::find(owners.begin(), owners.end(), peer_id) == owners.end()) {
            owners.push_back(peer_id);
        }
    }
    return owners;
}

template <typename T>
static bool NotifyGatewayToUser(int64_t user_id, uint32_t cmd, const T& request)
{
    const auto owners = GatewayOwners(user_id);
    if (owners.empty()) {
        // 兼容没有 owner 记录的旧连接/首次上线，广播后由各 Gateway 本地过滤。
        return NotifyGateway(cmd, request);
    }

    auto client = HubClient::Get();
    if (!client || !client->isConnected()) {
        WARN(logger) << "gateway push skipped: hub not connected, cmd=" << cmd;
        return false;
    }

    bool delivered = false;
    for (const uint32_t peer_id : owners) {
        chen::rpc::RpcRouting routing;
        routing.method = chen::rpc::RoutingMethod::DIRECT;
        routing.dst_peer_id = peer_id;
        try {
            delivered = client->notifyRouted(routing, cmd, request) || delivered;
        } catch (const std::exception& e) {
            WARN(logger) << "gateway push failed: peer=" << peer_id << " cmd=" << cmd << " err=" << e.what();
        }
    }
    return delivered;
}

static bool PresenceUserOnline(int64_t user_id)
{
    if (user_id <= 0) {
        return false;
    }
    auto reply = chen::RedisUtil::Cmd(GetRedisPoolName(), "smembers ws:user:%lld", static_cast<long long>(user_id));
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
        const std::string device_key = "ws:device:" + member.substr(pos + 1);
        auto exists = chen::RedisUtil::Cmd(GetRedisPoolName(), "exists %s", device_key.c_str());
        if (exists && exists->type == REDIS_REPLY_INTEGER && exists->integer > 0) {
            return true;
        }
        chen::RedisUtil::Cmd(
            GetRedisPoolName(), "srem ws:user:%lld %s", static_cast<long long>(user_id), member.c_str());
    }
    return false;
}

int64_t OnlineUserCount()
{
    auto reply = chen::RedisUtil::Cmd(GetRedisPoolName(), "smembers ws:online:users");
    if (!reply || reply->type != REDIS_REPLY_ARRAY) {
        return 0;
    }
    int64_t count = 0;
    for (size_t i = 0; i < reply->elements; ++i) {
        const auto* item = reply->element[i];
        if (!item || !item->str) {
            continue;
        }
        const int64_t user_id = std::strtoll(item->str, nullptr, 10);
        if (PresenceUserOnline(user_id)) {
            ++count;
        } else {
            chen::RedisUtil::Cmd(GetRedisPoolName(), "srem ws:online:users %lld", static_cast<long long>(user_id));
        }
    }
    return count;
}

int64_t OnlineDeviceCount()
{
    auto reply = chen::RedisUtil::Cmd(GetRedisPoolName(), "smembers ws:online:devices");
    if (!reply || reply->type != REDIS_REPLY_ARRAY) {
        return 0;
    }

    int64_t count = 0;
    for (size_t i = 0; i < reply->elements; ++i) {
        const auto* item = reply->element[i];
        if (!item || !item->str) {
            continue;
        }
        const std::string device_id = item->str;
        const std::string device_key = "ws:device:" + device_id;
        auto exists = chen::RedisUtil::Cmd(GetRedisPoolName(), "exists %s", device_key.c_str());
        if (exists && exists->type == REDIS_REPLY_INTEGER && exists->integer > 0) {
            ++count;
        } else {
            chen::RedisUtil::Cmd(
                GetRedisPoolName(), "srem ws:online:devices %s", device_id.c_str());
        }
    }
    return count;
}

bool IsUserOnline(int64_t user_id)
{
    return PresenceUserOnline(user_id);
}

int32_t SendNotificationToUser(int64_t user_id, const std::string& message)
{
    if (user_id <= 0) {
        return -1;
    }
    tagPushReq req{};
    req.Uid = user_id;
    req.Message = BuildChannelMessage(message, "notification");
    return NotifyGatewayToUser(user_id, GW_CMD_PUSH, req) ? 0 : -1;
}

void BroadcastNotification(const std::string& message)
{
    tagBroadcastReq req{};
    req.Message = BuildChannelMessage(message, "notification");
    NotifyGateway(GW_CMD_BROADCAST, req);
}

int32_t SendChatToUser(int64_t user_id, const std::string& message)
{
    if (user_id <= 0) {
        return -1;
    }
    tagPushReq req{};
    req.Uid = user_id;
    req.Message = BuildChannelMessage(message, "chat");
    return NotifyGatewayToUser(user_id, GW_CMD_PUSH, req) ? 0 : -1;
}

void CloseUserConnections(int64_t user_id, const std::string& message)
{
    if (user_id <= 0) {
        return;
    }
    tagCloseUserReq req{};
    req.Uid = user_id;
    req.Message = message;
    NotifyGatewayToUser(user_id, GW_CMD_CLOSE_USER, req);
}

void CloseDeviceConnection(const std::string& device_id, const std::string& message)
{
    if (device_id.empty()) {
        return;
    }
    tagCloseDeviceReq req{};
    req.DeviceId = device_id;
    req.Message = message;
    NotifyGateway(GW_CMD_CLOSE_DEVICE, req);
}

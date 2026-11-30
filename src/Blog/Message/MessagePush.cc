#include "MessagePush.hpp"

#include "../../Common/HubClient.hpp"
#include "../../Common/RpcConfig.hpp"
#include "../Config/AppConfig.hpp"

#include <Chen/DB/Redis.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Rpc/RpcClient.hpp>
#include <Chen/Util/JsonUtil.hpp>

#include <json/json.h>

#include <cstdlib>
#include <exception>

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
    return NotifyGateway(GW_CMD_PUSH, req) ? 0 : -1;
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
    return NotifyGateway(GW_CMD_PUSH, req) ? 0 : -1;
}

void CloseUserConnections(int64_t user_id, const std::string& message)
{
    if (user_id <= 0) {
        return;
    }
    tagCloseUserReq req{};
    req.Uid = user_id;
    req.Message = message;
    NotifyGateway(GW_CMD_CLOSE_USER, req);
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

#include "GatewayPushRpc.hpp"

#include <Chen/Log/Log.hpp>

#include "protocol_gw_chat.h" // IWYU pragma: keep

static chen::Logger::ptr logger = LOG_ROOT();

size_t GatewaySendToUser(int64_t uid, const std::string& message);
size_t GatewayBroadcast(const std::string& message);
size_t GatewayCloseUser(int64_t uid, const std::string& message);
size_t GatewayCloseDevice(const std::string& device_id, const std::string& message);

static int32_t HandlePush(const tagPushReq& req)
{
    GatewaySendToUser(req.Uid, req.Message);
    return 0;
}

static int32_t HandleBroadcast(const tagBroadcastReq& req)
{
    GatewayBroadcast(req.Message);
    return 0;
}

static int32_t HandleCloseUser(const tagCloseUserReq& req)
{
    GatewayCloseUser(req.Uid, req.Message);
    return 0;
}

static int32_t HandleCloseDevice(const tagCloseDeviceReq& req)
{
    GatewayCloseDevice(req.DeviceId, req.Message);
    return 0;
}

bool GatewayPushRpcInit(const chen::rpc::RpcClient::ptr& client)
{
    if (!client || !client->isConnected()) {
        return false;
    }

    client->registerMethod(GW_CMD_PUSH, HandlePush);
    client->registerMethod(GW_CMD_BROADCAST, HandleBroadcast);
    client->registerMethod(GW_CMD_CLOSE_USER, HandleCloseUser);
    client->registerMethod(GW_CMD_CLOSE_DEVICE, HandleCloseDevice);
    INFO(logger) << "GatewayPushRpc registered: push=" << GW_CMD_PUSH << " broadcast=" << GW_CMD_BROADCAST
                 << " close_user=" << GW_CMD_CLOSE_USER << " close_device=" << GW_CMD_CLOSE_DEVICE;
    return true;
}

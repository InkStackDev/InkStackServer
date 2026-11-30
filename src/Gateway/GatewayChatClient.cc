#include "GatewayChatClient.hpp"

#include "../Common/HubClient.hpp"
#include "../Common/RpcConfig.hpp"

#include <Chen/Log/Log.hpp>

static chen::Logger::ptr logger = LOG_ROOT();

static chen::rpc::RpcRouting BlogRouting(int64_t uid)
{
    chen::rpc::RpcRouting routing;
    routing.method = chen::rpc::RoutingMethod::GROUPID;
    const uint32_t group = GetRpcConf().bus_id.group;
    routing.func_id = ((group ? group : 1) << 8) | 2;
    routing.group_id = static_cast<uint32_t>(uid);
    return routing;
}

bool GatewayChatSend(
    int64_t uid,
    int64_t conversation_id,
    const std::string& client_id,
    const std::string& text,
    tagChatSendRsp& response)
{
    auto client = HubClient::Get();
    if (!client || !client->isConnected()) {
        WARN(logger) << "GatewayChatSend: hub not connected";
        return false;
    }

    tagChatSendReq req{};
    req.Uid = uid;
    req.ConversationId = conversation_id;
    req.ClientId = client_id;
    req.Text = text;

    try {
        response = client->callRoutedWithTimeout<tagChatSendRsp>(
            GetRpcConf().timeout_ms, BlogRouting(uid), GW_CMD_CHAT_SEND, req);
        return true;
    } catch (const std::exception& e) {
        WARN(logger) << "GatewayChatSend failed: " << e.what();
        return false;
    }
}

bool GatewayChatRead(int64_t uid, int64_t conversation_id, tagChatReadRsp& response)
{
    auto client = HubClient::Get();
    if (!client || !client->isConnected()) {
        WARN(logger) << "GatewayChatRead: hub not connected";
        return false;
    }

    tagChatReadReq req{};
    req.Uid = uid;
    req.ConversationId = conversation_id;

    try {
        response = client->callRoutedWithTimeout<tagChatReadRsp>(
            GetRpcConf().timeout_ms, BlogRouting(uid), GW_CMD_CHAT_READ, req);
        return true;
    } catch (const std::exception& e) {
        WARN(logger) << "GatewayChatRead failed: " << e.what();
        return false;
    }
}

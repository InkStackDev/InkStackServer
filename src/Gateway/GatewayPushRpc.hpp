/**
 * @file GatewayPushRpc.hpp
 * @brief 网关下行推送 RPC 的 Gateway 侧处理器
 * @author Christins
 * @date 2026-11-30
 * @copyright Apache 2.0
 */
#pragma once

#include <Chen/Rpc/RpcClient.hpp>

/**
 * @brief 注册网关推送/关闭/广播 RPC
 * @details 由 GatewayModule 在 Hub 连接建立/重连后调用。
 */
bool GatewayPushRpcInit(const chen::rpc::RpcClient::ptr& client);

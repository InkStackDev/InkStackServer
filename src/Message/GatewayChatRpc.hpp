/**
 * @file GatewayChatRpc.hpp
 * @brief Gateway 私信 RPC 的 Blog 侧处理器
 * @author Christins
 * @date 2026-11-30
 * @copyright Apache 2.0
 */
#pragma once

#include <Chen/Rpc/RpcClient.hpp>

/**
 * @brief 注册 Gateway 私信 RPC
 * @details 由 BlogModule 在 Hub 连接建立/重连后调用。
 */
bool GatewayChatRpcInit(const chen::rpc::RpcClient::ptr& client);

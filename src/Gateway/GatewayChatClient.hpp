/**
 * @file GatewayChatClient.hpp
 * @brief Gateway 调用 Blog 私信 RPC 的客户端
 * @author Christins
 * @date 2026-11-30
 * @copyright Apache 2.0
 */
#pragma once

#include <cstdint>
#include <string>

#include "protocol_gw_chat.h" // IWYU pragma: keep

/**
 * @brief 通过 Hub 调用 Blog 的发送私信 RPC
 * @param uid 已认证用户
 * @param conversation_id 会话ID
 * @param client_id 客户端消息序号
 * @param text 消息正文
 * @param response 协议响应
 * @return false 表示 RPC 不可用或调用失败
 */
bool GatewayChatSend(
    int64_t uid,
    int64_t conversation_id,
    const std::string& client_id,
    const std::string& text,
    tagChatSendRsp& response);

/**
 * @brief 通过 Hub 调用 Blog 的标记已读 RPC
 * @param uid 已认证用户
 * @param conversation_id 会话ID
 * @param response 协议响应
 * @return false 表示 RPC 不可用或调用失败
 */
bool GatewayChatRead(int64_t uid, int64_t conversation_id, tagChatReadRsp& response);

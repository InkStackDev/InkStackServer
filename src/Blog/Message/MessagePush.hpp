/**
 * @file MessagePush.hpp
 * @brief 业务下行消息统一入口（经 Hub 投递到 WS Gateway）
 * @author Christins
 * @date 2026-11-30
 * @copyright Apache 2.0
 */
#pragma once

#include <string>

/// 向用户推送 notification 通道消息；返回 0 已投递，-1 不在线/投递失败
int32_t SendNotificationToUser(int64_t user_id, const std::string& message);

/// 向所有在线用户广播 notification 通道消息
void BroadcastNotification(const std::string& message);

/// 向用户推送 chat 通道消息；返回 0 已投递，-1 不在线/投递失败
int32_t SendChatToUser(int64_t user_id, const std::string& message);

/// 关闭指定用户全部网关连接
void CloseUserConnections(int64_t user_id, const std::string& message);

/// 关闭指定设备网关连接
void CloseDeviceConnection(const std::string& device_id, const std::string& message);

/// 全局在线用户数（Redis presence）
int64_t OnlineUserCount();

/// 全局在线 WebSocket 设备/连接数（跨 Gateway 实例，Redis presence）
/// @note Gateway 每个设备只保留一个连接，因此设备数与 WS 活跃连接数一致。
int64_t OnlineDeviceCount();

/// 用户是否有任意网关连接在线
bool IsUserOnline(int64_t user_id);

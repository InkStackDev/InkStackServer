/**
 * @file GatewayMetrics.hpp
 * @brief Gateway 运行指标快照发布
 * @author Christins
 * @date 2026-11-30
 * @copyright Apache 2.0
 */
#pragma once

/**
 * @brief 把 Gateway 指标写入 Redis（供 Blog 的 metrics 聚合读取）
 */
void GatewayPublishMetrics();

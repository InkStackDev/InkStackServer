/**
 * @file ArticleSubscriptionNotifyService.hpp
 * @brief 新文章发布后通知已确认的邮件订阅用户
 * @author Christins
 * @date 2026-12-20
 * @copyright Apache 2.0
 */
#pragma once

#include <cstdint>

class ArticleSubscriptionNotifyService {
public:
    /**
     * @brief 投递新文章通知事件（异步，不阻塞发布）
     */
    static void Enqueue(int64_t article_id);

    /**
     * @brief 加载订阅用户并逐封投递邮件
     */
    static void Dispatch(int64_t article_id);
};

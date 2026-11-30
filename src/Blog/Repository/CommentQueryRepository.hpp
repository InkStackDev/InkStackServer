/**
 * @file CommentQueryRepository.hpp
 * @brief 评论列表/计数/统计查询
 * @author Christins
 * @date 2026-11-22
 * @copyright Apache 2.0
 */
#pragma once

#include "DB/CommentInfo.hpp"

#include <Chen/DB/DB.hpp>

#include <cstdint>
#include <string>
#include <vector>

class CommentQueryRepository {
public:
    struct Stats {
        int64_t total = 0;
        int64_t pending = 0;
        int64_t approved = 0;
        int64_t spam = 0;
        int64_t reported = 0;
    };

    static void ListAllByArticle(std::vector<DB::CommentInfo::ptr>& results, int64_t article_id, chen::IDB::ptr conn);

    static void ListByArticle(
        std::vector<DB::CommentInfo::ptr>& results,
        int64_t article_id,
        uint64_t offset,
        uint64_t size,
        chen::IDB::ptr conn);

    static void ListReplies(
        std::vector<DB::CommentInfo::ptr>& results,
        int64_t parent_id,
        uint64_t offset,
        uint64_t size,
        chen::IDB::ptr conn);

    static int64_t CountByArticle(int64_t article_id, chen::IDB::ptr conn);

    static int64_t CountReplies(int64_t parent_id, chen::IDB::ptr conn);

    /**
     * @brief 批量统计每个用户的评论数（未删除）
     */
    static void CountByUsers(
        const std::vector<int64_t>& user_ids,
        std::vector<std::pair<int64_t, int64_t>>& rows,
        chen::IDB::ptr conn);

    /**
     * @brief 统计一组文章下的评论数（未删除）
     */
    static int64_t CountByArticles(const std::vector<int64_t>& article_ids, chen::IDB::ptr conn);

    /**
     * @brief 某用户的全部评论（未删除）
     */
    static void ListByUserId(std::vector<DB::CommentInfo::ptr>& results, int64_t user_id, chen::IDB::ptr conn);

    /**
     * @brief 某用户在 cutoff 之后创建的评论时间戳（贡献热力图用）
     */
    static void ListCreateTimesByUser(
        int64_t user_id,
        int64_t cutoff,
        std::vector<int64_t>& timestamps,
        chen::IDB::ptr conn);

    static int64_t ListByAdmin(
        std::vector<DB::CommentInfo::ptr>& results,
        int64_t page_num,
        int64_t page_size,
        int32_t status,
        const std::string& keyword,
        int64_t article_id,
        int32_t is_reported,
        chen::IDB::ptr conn);

    /**
     * @brief 按创建时间倒序取某状态的最近评论
     * @return 该状态总数；查询失败返回 0
     */
    static int64_t ListRecentByStatus(
        std::vector<DB::CommentInfo::ptr>& results,
        int32_t status,
        int32_t limit,
        chen::IDB::ptr conn);

    struct ActivityStats {
        int64_t this_week = 0;
        int64_t last_week = 0;
        int64_t today = 0;
        int64_t yesterday = 0;
    };

    /**
     * @brief 一次聚合查询统计创建量（按创建时间窗口）
     */
    static ActivityStats GetActivityStats(
        int64_t week_ago_start,
        int64_t two_weeks_ago_start,
        int64_t today_start,
        int64_t yesterday_start,
        chen::IDB::ptr conn);

    static Stats GetStats(chen::IDB::ptr conn);

    /**
     * @brief 某篇文章的评论发生变化，失效其计数/列表缓存
     */
    static void InvalidateArticle(int64_t article_id);

    /**
     * @brief 某条评论的回复发生变化，失效其回复数缓存
     */
    static void InvalidateReplies(int64_t parent_id);

    /**
     * @brief 评论状态/可见性变化，失效统计缓存
     */
    static void InvalidateStats();
};

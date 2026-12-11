/**
 * @file BookmarkRepository.hpp
 * @brief 用户收藏单表读写
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include "DB/BookmarkInfo.hpp"

#include <Chen/DB/DB.hpp>

#include <utility>
#include <vector>

/**
 * @brief 收藏 Repository
 * @details 一行代表「某篇文章在某个收藏夹中」；folder_id=0 表示未归类。
 */
class BookmarkRepository {
public:
    static bool Get(
        int64_t user_id,
        int64_t article_id,
        int64_t folder_id,
        DB::BookmarkInfo::ptr& out,
        chen::IDB::ptr conn);

    static bool Insert(DB::BookmarkInfo::ptr info, chen::IDB::ptr conn);

    /**
     * @brief 删除收藏；folder_id<=0 表示删除该文章的全部收藏行
     * @return 删除行数，负数表示失败
     */
    static int Delete(int64_t user_id, int64_t article_id, int64_t folder_id, chen::IDB::ptr conn);

    /**
     * @brief 精确删除某篇文章在指定收藏夹中的记录，folder_id=0 表示未归类
     * @return 删除行数，负数表示失败
     */
    static int DeleteExact(int64_t user_id, int64_t article_id, int64_t folder_id, chen::IDB::ptr conn);

    static int64_t CountByUserArticle(int64_t user_id, int64_t article_id, chen::IDB::ptr conn);

    static int64_t CountByFolder(int64_t folder_id, chen::IDB::ptr conn);

    static int64_t CountDistinctArticles(int64_t user_id, int64_t folder_id, chen::IDB::ptr conn);

    /**
     * @brief 按文章去重后的收藏列表，bookmarked_at 取该文章最近一次收藏时间
     */
    static bool ListDistinctArticles(
        int64_t user_id,
        int64_t folder_id,
        int64_t offset,
        int64_t size,
        std::vector<std::pair<int64_t, int64_t>>& out,
        chen::IDB::ptr conn);

    static bool ListByFolder(
        int64_t user_id,
        int64_t folder_id,
        std::vector<DB::BookmarkInfo::ptr>& out,
        chen::IDB::ptr conn);

    /**
     * @brief 删除某个收藏夹内的全部收藏记录
     * @return 0 成功，非 0 失败
     */
    static int DeleteByFolder(int64_t user_id, int64_t folder_id, chen::IDB::ptr conn);
};

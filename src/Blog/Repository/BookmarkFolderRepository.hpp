/**
 * @file BookmarkFolderRepository.hpp
 * @brief 收藏夹单表读写
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include "DB/BookmarkFolderInfo.hpp"

#include <Chen/DB/DB.hpp>

#include <vector>

class BookmarkFolderRepository {
public:
    static bool Get(int64_t id, DB::BookmarkFolderInfo::ptr& out, chen::IDB::ptr conn);

    static bool ListByUser(int64_t user_id, std::vector<DB::BookmarkFolderInfo::ptr>& out, chen::IDB::ptr conn);

    static int64_t CountByUser(int64_t user_id, chen::IDB::ptr conn);

    static bool Insert(DB::BookmarkFolderInfo::ptr info, chen::IDB::ptr conn);
};

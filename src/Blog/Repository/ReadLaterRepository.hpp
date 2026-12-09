/**
 * @file ReadLaterRepository.hpp
 * @brief 稍后读单表读写
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include "DB/ReadLaterInfo.hpp"

#include <Chen/DB/DB.hpp>

#include <vector>

class ReadLaterRepository {
public:
    static bool Get(int64_t user_id, int64_t article_id, DB::ReadLaterInfo::ptr& out, chen::IDB::ptr conn);

    static bool Insert(DB::ReadLaterInfo::ptr info, chen::IDB::ptr conn);

    static bool Update(DB::ReadLaterInfo::ptr info, chen::IDB::ptr conn);

    static int Delete(int64_t user_id, int64_t article_id, chen::IDB::ptr conn);

    static int64_t CountByUser(int64_t user_id, chen::IDB::ptr conn);

    static bool ListByUser(
        int64_t user_id,
        int64_t offset,
        int64_t size,
        std::vector<DB::ReadLaterInfo::ptr>& out,
        chen::IDB::ptr conn);
};

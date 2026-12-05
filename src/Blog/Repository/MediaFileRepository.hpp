/**
 * @file MediaFileRepository.hpp
 * @brief 媒体文件单表读写与筛选
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include "DB/MediaFileInfo.hpp"

#include <Chen/DB/DB.hpp>

#include <string>
#include <vector>

class MediaFileRepository {
public:
    struct Filter {
        std::string search;
        int32_t type = 0;
        int64_t folder_id = -1;
        std::vector<std::string> tags;
    };

    static bool Get(int64_t id, DB::MediaFileInfo::ptr& out, chen::IDB::ptr conn);

    static bool List(
        const Filter& filter,
        int64_t offset,
        int64_t size,
        std::vector<DB::MediaFileInfo::ptr>& out,
        int64_t& total,
        chen::IDB::ptr conn);

    static bool SumSize(const Filter& filter, int64_t& total_size, chen::IDB::ptr conn);

    static bool Update(DB::MediaFileInfo::ptr info, chen::IDB::ptr conn);

    static int SoftDelete(const std::vector<int64_t>& ids, chen::IDB::ptr conn);

    static int64_t CountByFolder(int64_t folder_id, chen::IDB::ptr conn);

    static int64_t SizeByFolder(int64_t folder_id, chen::IDB::ptr conn);
};

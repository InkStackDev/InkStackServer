/**
 * @file MediaFolderRepository.hpp
 * @brief 媒体文件夹单表读写
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include "DB/MediaFolderInfo.hpp"

#include <Chen/DB/DB.hpp>

#include <string>
#include <vector>

class MediaFolderRepository {
public:
    static bool Get(int64_t id, DB::MediaFolderInfo::ptr& out, chen::IDB::ptr conn);

    static bool GetByPath(const std::string& path, DB::MediaFolderInfo::ptr& out, chen::IDB::ptr conn);

    static bool List(std::vector<DB::MediaFolderInfo::ptr>& out, chen::IDB::ptr conn);
};

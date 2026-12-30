/**
 * @file SystemSettingsRepository.hpp
 * @brief 系统设置单行表读写
 * @author Christins
 * @date 2026-11-22
 * @copyright Apache 2.0
 */
#pragma once

#include "DB/SystemSettingsInfo.hpp"

#include <Chen/DB/DB.hpp>

#include <cstdint>

class SystemSettingsRepository {
public:
    static DB::SystemSettingsInfo::ptr Get(int64_t id, chen::IDB::ptr conn);

    static bool Insert(DB::SystemSettingsInfo::ptr info, chen::IDB::ptr conn);

    /**
     * @brief id=1 的设置行不存在时插入默认行
     * @return 插入成功返回 true；行已存在（唯一键冲突）或插入失败返回 false
     * @details 只写主键，其余字段使用表默认值；依赖主键避免多个 worker 并发初始化时产生多行。
     */
    static bool InsertDefaultIfAbsent(chen::IDB::ptr conn);

    static bool InsertOrUpdate(DB::SystemSettingsInfo::ptr info, chen::IDB::ptr conn);
};

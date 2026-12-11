/**
 * @file Pagination.hpp
 * @brief 统一 page/size 分页解析与响应组装
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include <Chen/Http/Http.hpp>
#include <json/json.h>

#include "../SessionData.hpp"

/**
 * @brief 分页请求参数
 * @details page 从 1 开始；size 默认 20、上限 100
 */
struct PageRequest {
    int32_t page = 1;
    int32_t size = 20;

    int64_t offset() const { return static_cast<int64_t>(page - 1) * size; }
};

/**
 * @brief 解析 page/size，缺省时使用默认值
 * @return false 表示参数非法，result 已设置错误码
 */
bool ParsePageRequest(
    chen::http::HttpRequest::ptr request,
    PageRequest& out,
    Result::ptr result,
    int32_t default_size = 20);

/**
 * @brief 写入 list/total/page/size/has_more，所有分页列表统一使用该结构
 */
void FillPageData(Result::ptr result, const PageRequest& page, int64_t total, const Json::Value& list);

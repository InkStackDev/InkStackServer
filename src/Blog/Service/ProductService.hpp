/**
 * @file ProductService.hpp
 * @brief 产品包展示（静态配置）
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include <string>
#include <vector>

class ProductService {
public:
    struct Item {
        int64_t id = 0;
        std::string name;
        std::string description;
        std::string category;
        std::vector<std::string> tech_stack;
        std::string version;
        std::string link;
        int64_t users = 0;
        std::string cover;
        int32_t sort = 0;
    };

    /**
     * @brief 从 `<work_path>/config/products.json` 读取产品列表
     * @details 文件不存在或格式错误时返回空列表，不视为服务错误。
     */
    static bool List(const std::string& category, int64_t offset, int64_t size, std::vector<Item>& out, int64_t& total);
};

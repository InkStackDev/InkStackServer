#include "ProductService.hpp"

#include "../Config/AppConfig.hpp"

#include <Chen/Log/Log.hpp>
#include <Chen/Util/FSUtil.hpp>
#include <Chen/Util/JsonUtil.hpp>

#include <algorithm>

#include <json/json.h>

static chen::Logger::ptr logger = LOG_ROOT();

static bool LoadProducts(std::vector<ProductService::Item>& out)
{
    out.clear();
    const std::string path = GetServerWorkPath() + "/config/products.conf";
    std::string content;
    try {
        content = chen::FSUtil::ReadFileToString(path);
    } catch (...) {
        WARN(logger) << "products config not found: " << path;
        return true;
    }
    Json::Value root;
    if (!chen::JsonUtil::FromString(root, content) || !root.isArray()) {
        ERROR(logger) << "invalid products config: " << path;
        return false;
    }
    for (const auto& node : root) {
        if (!node.isObject()) {
            continue;
        }
        ProductService::Item item;
        item.id = node.get("id", 0).asInt64();
        item.name = node.get("name", "").asString();
        item.description = node.get("description", "").asString();
        item.category = node.get("category", "").asString();
        item.version = node.get("version", "").asString();
        item.link = node.get("link", "").asString();
        item.users = node.get("users", 0).asInt64();
        item.cover = node.get("cover", "").asString();
        item.sort = node.get("sort", 0).asInt();
        if (node["tech_stack"].isArray()) {
            for (const auto& tag : node["tech_stack"]) {
                if (tag.isString()) {
                    item.tech_stack.push_back(tag.asString());
                }
            }
        }
        out.push_back(std::move(item));
    }
    std::sort(out.begin(), out.end(), [](const ProductService::Item& lhs, const ProductService::Item& rhs) {
        if (lhs.sort != rhs.sort) {
            return lhs.sort < rhs.sort;
        }
        return lhs.id < rhs.id;
    });
    return true;
}

bool ProductService::List(
    const std::string& category,
    int64_t offset,
    int64_t size,
    std::vector<Item>& out,
    int64_t& total)
{
    out.clear();
    total = 0;
    std::vector<Item> all;
    if (!LoadProducts(all)) {
        return false;
    }
    if (category.empty()) {
        out = std::move(all);
    } else {
        for (auto& item : all) {
            if (item.category == category) {
                out.push_back(std::move(item));
            }
        }
    }
    total = static_cast<int64_t>(out.size());
    if (offset >= total) {
        out.clear();
        return true;
    }
    const int64_t end = std::min<int64_t>(total, offset + size);
    out = std::vector<Item>(out.begin() + offset, out.begin() + end);
    return true;
}

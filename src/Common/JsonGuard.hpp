/**
 * @file JsonGuard.hpp
 * @brief JSON 输入大小与嵌套深度防护
 * @author Christins
 * @date 2026-12-03
 * @copyright Apache 2.0
 */
#pragma once

#include <string>

/// JSON 请求体/WS 帧最大字节数
constexpr size_t kMaxJsonBodyBytes = 1024 * 1024;
/// JSON 最大嵌套深度，避免递归解析耗尽协程栈
constexpr size_t kMaxJsonNestingDepth = 64;

/**
 * @brief 检查 JSON 文本的嵌套深度是否安全
 * @param text JSON 文本
 * @param max_depth 最大嵌套层数
 * @return 深度未超限返回 true；字符串内的括号不计数
 * @note 只做括号深度扫描，不替代后续 JsonUtil::FromString 的语法校验。
 */
inline bool IsJsonNestingSafe(const std::string& text, size_t max_depth = kMaxJsonNestingDepth)
{
    size_t depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (char ch : text) {
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (ch == '\\') {
                escaped = true;
            } else if (ch == '"') {
                in_string = false;
            }
            continue;
        }
        if (ch == '"') {
            in_string = true;
            continue;
        }
        if (ch == '{' || ch == '[') {
            depth++;
            if (depth > max_depth) {
                return false;
            }
        } else if (ch == '}' || ch == ']') {
            if (depth > 0) {
                depth--;
            }
        }
    }
    return true;
}

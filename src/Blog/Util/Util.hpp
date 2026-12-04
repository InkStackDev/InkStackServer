/**
 * @file Util.hpp
 * @brief 通用工具函数（邮箱/账号校验、用户ID编解码等）
 * @author Christins
 * @date 2026-06-03
 * @copyright Apache 2.0
 */
#pragma once

#include <Chen/DB/MySQL.hpp>
#include <Chen/Http/SSESession.hpp>
#include <Chen/Util/Util.hpp>

#include <sys/statvfs.h>

chen::IDB::ptr GetDB();

/**
 * @brief 生成密码哈希（bcrypt，含随机盐）
 * @param password 明文密码
 * @return bcrypt 哈希；失败返回空串
 */
std::string HashPassword(const std::string& password);

/**
 * @brief 校验密码，兼容历史无盐 MD5 哈希
 * @param password 明文密码
 * @param stored 数据库中保存的哈希
 * @return 是否匹配
 */
bool VerifyPassword(const std::string& password, const std::string& stored);

/**
 * @brief 判断是否为历史 MD5 哈希（登录成功后用于透明升级为 bcrypt）
 * @param stored 数据库中保存的哈希
 * @return 是否为 32 位十六进制 MD5
 */
bool IsLegacyPasswordHash(const std::string& stored);

struct DiskUsage {
    int64_t total_size;
    int64_t used_size;
    int64_t available_size;
};

/**
 * @brief 当前进程内存与线程信息（读取 /proc/self/status）
 * @note 非 Linux 平台或读取失败时字段为 -1
 */
struct ProcessMemoryInfo {
    int64_t rss_kb = -1;
    int64_t vm_kb = -1;
    int64_t threads = -1;
};

/**
 * @brief 系统内存信息（读取 /proc/meminfo）
 * @note 非 Linux 平台或读取失败时字段为 -1
 */
struct SystemMemoryInfo {
    int64_t total_kb = -1;
    int64_t available_kb = -1;
};

/**
 * @brief 读取当前进程内存与线程信息
 */
ProcessMemoryInfo GetProcessMemoryInfo();

/**
 * @brief 读取系统内存信息
 */
SystemMemoryInfo GetSystemMemoryInfo();

inline DiskUsage GetDiskUsage(const std::string& path = ".")
{
    DiskUsage du = {0, 0, 0};
    struct statvfs vfs;
    if (statvfs(path.c_str(), &vfs) == 0) {
        du.total_size = vfs.f_frsize * vfs.f_blocks;
        du.available_size = vfs.f_frsize * vfs.f_bavail;
        du.used_size = du.total_size - du.available_size;
    }
    return du;
}

inline bool IsEmail(const std::string& str)
{
    // 本地部分最多 64 字节，整个地址最多 254 字节；不用 std::regex，避免长输入回溯。
    if (str.size() < 6 || str.size() > 254) {
        return false;
    }

    const size_t at = str.find('@');
    if (at == std::string::npos || at == 0 || at + 1 >= str.size()) {
        return false;
    }
    if (str.find('@', at + 1) != std::string::npos) {
        return false;
    }

    auto is_alnum = [](char ch) {
        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    };
    auto is_lower_alpha = [](char ch) {
        return ch >= 'a' && ch <= 'z';
    };
    auto is_lower_alnum = [](char ch) {
        return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z');
    };

    const std::string local = str.substr(0, at);
    if (local.size() > 64) {
        return false;
    }
    for (char ch : local) {
        if (!is_alnum(ch) && ch != '-' && ch != '_' && ch != '.') {
            return false;
        }
    }

    const std::string domain = str.substr(at + 1);
    if (domain.size() > 253) {
        return false;
    }

    const size_t first_dot = domain.find('.');
    if (first_dot == std::string::npos || first_dot == 0) {
        return false;
    }
    const size_t second_dot = domain.find('.', first_dot + 1);
    if (second_dot != std::string::npos && domain.find('.', second_dot + 1) != std::string::npos) {
        return false;
    }

    const std::string first_label = domain.substr(0, first_dot);
    for (char ch : first_label) {
        if (!is_lower_alnum(ch)) {
            return false;
        }
    }

    if (second_dot == std::string::npos) {
        const std::string tld = domain.substr(first_dot + 1);
        if (tld.size() < 2 || tld.size() > 8) {
            return false;
        }
        for (char ch : tld) {
            if (!is_lower_alpha(ch)) {
                return false;
            }
        }
        return true;
    }

    const std::string second_label = domain.substr(first_dot + 1, second_dot - first_dot - 1);
    const std::string tld = domain.substr(second_dot + 1);
    if (second_label.size() < 2 || second_label.size() > 8 || tld.size() < 2 || tld.size() > 8) {
        return false;
    }
    for (char ch : second_label) {
        if (!is_lower_alpha(ch)) {
            return false;
        }
    }
    for (char ch : tld) {
        if (!is_lower_alpha(ch)) {
            return false;
        }
    }
    return true;
}

/**
 * @brief 解析 SMTP 加密方式，判断是否需要隐式 TLS（SMTPS）
 * @param encryption 系统设置中的 smtp_encryption：none / ssl / tls
 * @param use_ssl 输出：true 表示连接后立即 TLS 握手（465），false 表示明文连接
 * @return 当前 SDK 是否支持该加密方式
 * @note chen::SmtpClient 只实现了隐式 TLS，不实现 STARTTLS（587），
 *       因此 tls/starttls 配置会被判为不支持，避免明文连接被服务端拒绝。
 */
inline bool ResolveSmtpTls(const std::string& encryption, bool& use_ssl)
{
    std::string mode = chen::StringUtil::ToLower(encryption);
    if (mode.empty() || mode == "ssl" || mode == "smtps") {
        // 未配置时保持历史行为：按隐式 TLS 处理
        use_ssl = true;
        return true;
    }
    if (mode == "none" || mode == "plain" || mode == "off") {
        use_ssl = false;
        return true;
    }
    // tls / starttls：需要在明文连接上升级，SDK 不支持
    use_ssl = false;
    return false;
}

inline bool IsValidAccount(const std::string& str)
{
    // 总长度 5~16：首字符必须是字母，后续只能是字母、数字、-、_、.。
    if (str.size() < 5 || str.size() > 16) {
        return false;
    }
    auto is_alpha = [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    };
    auto is_alnum = [is_alpha](char ch) {
        return is_alpha(ch) || (ch >= '0' && ch <= '9');
    };
    if (!is_alpha(str[0])) {
        return false;
    }
    for (size_t i = 1; i < str.size(); i++) {
        const char ch = str[i];
        if (!is_alnum(ch) && ch != '-' && ch != '_' && ch != '.') {
            return false;
        }
    }
    return true;
}

/**
 * @brief 校验并归一化 OAuth 登录后的站内回跳路径
 * @param raw 原始 redirect 参数
 * @return 合法的站内路径；非法时返回 /index
 * @note 限制 2048 字节，只允许站内绝对路径，禁止 // 开头，避免开放重定向。
 */
inline std::string NormalizeRedirectPath(const std::string& raw)
{
    if (raw.empty() || raw.size() > 2048 || raw[0] != '/') {
        return "/index";
    }
    if (raw.size() >= 2 && raw[1] == '/') {
        return "/index";
    }
    for (char ch : raw) {
        const bool allowed = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')
            || ch == '_' || ch == '-' || ch == '.' || ch == '/' || ch == '?' || ch == '=' || ch == '&' || ch == '%';
        if (!allowed) {
            return "/index";
        }
    }
    return raw;
}

static const std::string kApiKeySecret = "BlogServer!2025$%^APIKey#@!SecretKey";

inline std::string EncryptApiKey(const std::string& api_key)
{
    if (api_key.empty()) {
        return "";
    }
    std::string data = api_key;
    for (size_t i = 0; i < data.size(); i++) {
        data[i] ^= kApiKeySecret[i % kApiKeySecret.size()];
    }
    return chen::StringUtil::Base64Encode(data);
}

inline std::string DecryptApiKey(const std::string& encrypted)
{
    if (encrypted.empty()) {
        return "";
    }
    std::string data = chen::StringUtil::Base64Decode(encrypted);
    if (data.empty()) {
        return "";
    }
    for (size_t i = 0; i < data.size(); i++) {
        data[i] ^= kApiKeySecret[i % kApiKeySecret.size()];
    }
    return data;
}

inline std::string MaskApiKey(const std::string& api_key)
{
    if (api_key.length() <= 8) {
        return std::string(api_key.length(), '*');
    }
    // 保留前4位和后4位，中间用星号替代
    return api_key.substr(0, 3) + std::string(api_key.length() - 8, '*') + api_key.substr(api_key.length() - 2);
}

inline void SendWX(const std::string& group, const std::string& msg)
{
    // TODO: ...
}

#define DEFINE_AND_CHECK_STRING(result, var, param)                                                                    \
    std::string var = request->getParam(param);                                                                        \
    if (var.empty()) {                                                                                                 \
        result->setErrnoFmt(PARAM_MISSING, "param %s is required", param);                                             \
        break;                                                                                                         \
    }

#define DEFINE_AND_CHECK_STRING_WITH_DEFAULT(result, var, param, default_val)                                          \
    std::string var = request->getParam(param, default_val);

#define DEFINE_AND_CHECK_TYPE(result, type, var, param)                                                                \
    type var;                                                                                                          \
    if (!request->checkGetParamAs(param, var)) {                                                                       \
        result->setErrnoFmt(PARAM_MISSING, "param %s is required", param);                                             \
        break;                                                                                                         \
    }

inline void SendSSEJson(
    chen::http::SSESession::ptr session,
    const std::string& type,
    const std::string& key,
    const std::string& value)
{
    Json::Value obj;
    obj["type"] = type;
    obj[key] = value;
    session->sendEvent(chen::JsonUtil::ToString(obj));
}

std::string GetRemoteIP(chen::http::HttpRequest::ptr request, chen::http::HttpSession::ptr session);

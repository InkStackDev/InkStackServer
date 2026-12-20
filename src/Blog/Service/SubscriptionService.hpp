/**
 * @file SubscriptionService.hpp
 * @brief 邮件订阅用例
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include <cstdint>
#include <string>

class SubscriptionService {
public:
    enum class Code {
        Ok,
        InvalidEmail,
        TooFrequent,
        SmtpNotConfigured,
        InvalidToken,
        DbError
    };

    /**
     * @brief 提交订阅
     * @param status 输出 pending / subscribed
     */
    static Code Subscribe(
        const std::string& email,
        const std::string& source,
        const std::string& lang,
        const std::string& base_url,
        int64_t user_id,
        std::string& status);

    static Code Confirm(const std::string& token);

    static Code Unsubscribe(const std::string& token);
};

/**
 * @file SubscriptionRepository.hpp
 * @brief 邮件订阅单表读写
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include "DB/SubscriptionInfo.hpp"

#include <Chen/DB/DB.hpp>

#include <cstdint>
#include <string>
#include <vector>

class SubscriptionRepository {
public:
    static bool GetByEmail(const std::string& email, DB::SubscriptionInfo::ptr& out, chen::IDB::ptr conn);

    static bool GetByConfirmToken(const std::string& token, DB::SubscriptionInfo::ptr& out, chen::IDB::ptr conn);

    static bool GetByUnsubscribeToken(const std::string& token, DB::SubscriptionInfo::ptr& out, chen::IDB::ptr conn);

    static bool Insert(DB::SubscriptionInfo::ptr info, chen::IDB::ptr conn);

    static bool Update(DB::SubscriptionInfo::ptr info, chen::IDB::ptr conn);

    static bool ListSubscribedAfter(
        int64_t after_id,
        int32_t limit,
        std::vector<DB::SubscriptionInfo::ptr>& out,
        chen::IDB::ptr conn);
};

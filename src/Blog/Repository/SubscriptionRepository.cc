#include "SubscriptionRepository.hpp"

#include <Chen/DB/QueryBuilder.hpp>
#include <Chen/Log/Log.hpp>

static bool QueryOne(
    const std::string& column,
    const std::string& value,
    DB::SubscriptionInfo::ptr& out,
    chen::IDB::ptr conn)
{
    out.reset();
    if (!conn) {
        return false;
    }
    auto qb = DB::SubscriptionInfoDao::newQuery();
    qb->where(column, "=", value)->limit(1);
    std::vector<DB::SubscriptionInfo::ptr> results;
    if (DB::SubscriptionInfoDao::QueryByBuilder(results, qb, conn) != 0 || results.empty()) {
        return false;
    }
    out = results.front();
    return true;
}

bool SubscriptionRepository::GetByEmail(const std::string& email, DB::SubscriptionInfo::ptr& out, chen::IDB::ptr conn)
{
    return QueryOne("email", email, out, conn);
}

bool SubscriptionRepository::GetByConfirmToken(
    const std::string& token,
    DB::SubscriptionInfo::ptr& out,
    chen::IDB::ptr conn)
{
    return QueryOne("confirm_token", token, out, conn);
}

bool SubscriptionRepository::GetByUnsubscribeToken(
    const std::string& token,
    DB::SubscriptionInfo::ptr& out,
    chen::IDB::ptr conn)
{
    return QueryOne("unsubscribe_token", token, out, conn);
}

bool SubscriptionRepository::Insert(DB::SubscriptionInfo::ptr info, chen::IDB::ptr conn)
{
    if (!info || !conn) {
        return false;
    }
    if (DB::SubscriptionInfoDao::Insert(info, conn) != 0) {
        ERROR(LOG_ROOT()) << "insert subscription failed, email=" << info->getEmail();
        return false;
    }
    return true;
}

bool SubscriptionRepository::Update(DB::SubscriptionInfo::ptr info, chen::IDB::ptr conn)
{
    if (!info || !conn) {
        return false;
    }
    if (DB::SubscriptionInfoDao::Update(info, conn) != 0) {
        ERROR(LOG_ROOT()) << "update subscription failed, id=" << info->getId();
        return false;
    }
    return true;
}

bool SubscriptionRepository::ListSubscribedAfter(
    int64_t after_id,
    int32_t limit,
    std::vector<DB::SubscriptionInfo::ptr>& out,
    chen::IDB::ptr conn)
{
    out.clear();
    if (!conn || limit <= 0) {
        return false;
    }
    auto qb = DB::SubscriptionInfoDao::newQuery();
    if (!qb) {
        return false;
    }
    qb->where("status", "=", (int64_t)2);
    qb->where("id", ">", after_id);
    qb->orderBy("id", "ASC");
    qb->limit(limit);
    return DB::SubscriptionInfoDao::QueryByBuilder(out, qb, conn) == 0;
}

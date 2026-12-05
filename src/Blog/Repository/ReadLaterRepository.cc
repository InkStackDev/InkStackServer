#include "ReadLaterRepository.hpp"

#include <Chen/DB/QueryBuilder.hpp>
#include <Chen/Log/Log.hpp>

static chen::Logger::ptr logger = LOG_ROOT();

bool ReadLaterRepository::Get(int64_t user_id, int64_t article_id, DB::ReadLaterInfo::ptr& out, chen::IDB::ptr conn)
{
    out.reset();
    if (!conn) {
        return false;
    }
    auto qb = DB::ReadLaterInfoDao::newQuery();
    qb->where("user_id", "=", user_id)->where("article_id", "=", article_id)->limit(1);
    std::vector<DB::ReadLaterInfo::ptr> results;
    if (DB::ReadLaterInfoDao::QueryByBuilder(results, qb, conn) != 0 || results.empty()) {
        return false;
    }
    out = results.front();
    return true;
}

bool ReadLaterRepository::Insert(DB::ReadLaterInfo::ptr info, chen::IDB::ptr conn)
{
    if (!info || !conn) {
        return false;
    }
    if (DB::ReadLaterInfoDao::Insert(info, conn) != 0) {
        ERROR(logger) << "insert read later failed, user_id=" << info->getUserId()
                      << " article_id=" << info->getArticleId();
        return false;
    }
    return true;
}

bool ReadLaterRepository::Update(DB::ReadLaterInfo::ptr info, chen::IDB::ptr conn)
{
    if (!info || !conn) {
        return false;
    }
    if (DB::ReadLaterInfoDao::Update(info, conn) != 0) {
        ERROR(logger) << "update read later failed, id=" << info->getId();
        return false;
    }
    return true;
}

int ReadLaterRepository::Delete(int64_t user_id, int64_t article_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return -1;
    }
    auto count_qb = DB::ReadLaterInfoDao::newQuery();
    count_qb->select("COUNT(*) AS cnt")->where("user_id", "=", user_id)->where("article_id", "=", article_id);
    auto data = count_qb->executeQuery(conn);
    if (!data || !data->next()) {
        return -1;
    }
    const int64_t matched = data->getInt64(0);
    if (matched == 0) {
        return 0;
    }
    auto qb = DB::ReadLaterInfoDao::newQuery();
    qb->where("user_id", "=", user_id)->where("article_id", "=", article_id);
    if (qb->executeDelete(conn) != 0) {
        return -1;
    }
    return static_cast<int>(matched);
}

int64_t ReadLaterRepository::CountByUser(int64_t user_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return 0;
    }
    auto qb = DB::ReadLaterInfoDao::newQuery();
    qb->select("COUNT(*) AS cnt")->where("user_id", "=", user_id);
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return 0;
    }
    return data->getInt64(0);
}

bool ReadLaterRepository::ListByUser(
    int64_t user_id,
    int64_t offset,
    int64_t size,
    std::vector<DB::ReadLaterInfo::ptr>& out,
    chen::IDB::ptr conn)
{
    out.clear();
    if (!conn) {
        return false;
    }
    auto qb = DB::ReadLaterInfoDao::newQuery();
    qb->where("user_id", "=", user_id)->orderBy("id", "DESC")->limit(size)->offset(offset);
    return DB::ReadLaterInfoDao::QueryByBuilder(out, qb, conn) == 0;
}

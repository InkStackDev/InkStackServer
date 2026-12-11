#include "BookmarkFolderRepository.hpp"

#include <Chen/DB/QueryBuilder.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/TimeUtil.hpp>

bool BookmarkFolderRepository::Get(int64_t id, DB::BookmarkFolderInfo::ptr& out, chen::IDB::ptr conn)
{
    out.reset();
    if (!conn || id <= 0) {
        return false;
    }
    out = DB::BookmarkFolderInfoDao::Query(id, conn);
    return out != nullptr;
}

bool BookmarkFolderRepository::ListByUser(
    int64_t user_id,
    std::vector<DB::BookmarkFolderInfo::ptr>& out,
    chen::IDB::ptr conn)
{
    out.clear();
    if (!conn) {
        return false;
    }
    auto qb = DB::BookmarkFolderInfoDao::newQuery();
    qb->where("user_id", "=", user_id)->orderBy("sort", "ASC")->orderBy("id", "ASC");
    return DB::BookmarkFolderInfoDao::QueryByBuilder(out, qb, conn) == 0;
}

int64_t BookmarkFolderRepository::CountByUser(int64_t user_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return 0;
    }
    auto qb = DB::BookmarkFolderInfoDao::newQuery();
    qb->select("COUNT(*) AS cnt")->where("user_id", "=", user_id);
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return 0;
    }
    return data->getInt64(0);
}

bool BookmarkFolderRepository::Insert(DB::BookmarkFolderInfo::ptr info, chen::IDB::ptr conn)
{
    if (!info || !conn) {
        return false;
    }
    if (DB::BookmarkFolderInfoDao::Insert(info, conn) != 0) {
        ERROR(LOG_ROOT()) << "insert bookmark folder failed, user_id=" << info->getUserId();
        return false;
    }
    return true;
}

bool BookmarkFolderRepository::ExistsName(
    int64_t user_id,
    const std::string& name,
    int64_t exclude_id,
    chen::IDB::ptr conn)
{
    if (!conn) {
        return false;
    }
    auto qb = DB::BookmarkFolderInfoDao::newQuery();
    qb->select("COUNT(*) AS cnt")->where("user_id", "=", user_id)->where("name", "=", name);
    if (exclude_id > 0) {
        qb->where("id", "<>", exclude_id);
    }
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return false;
    }
    return data->getInt64(0) > 0;
}

int32_t BookmarkFolderRepository::NextSort(int64_t user_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return 0;
    }
    auto qb = DB::BookmarkFolderInfoDao::newQuery();
    qb->select("COALESCE(MAX(sort), 0) + 1 AS next_sort")->where("user_id", "=", user_id);
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return 0;
    }
    return data->getInt32(0);
}

int BookmarkFolderRepository::UpdateName(int64_t id, int64_t user_id, const std::string& name, chen::IDB::ptr conn)
{
    if (!conn || id <= 0) {
        return -1;
    }
    auto qb = DB::BookmarkFolderInfoDao::newQuery();
    qb->set("name", name)
        ->set("update_time", chen::TimeUtil::GetCurrentSec())
        ->where("id", "=", id)
        ->where("user_id", "=", user_id);
    return qb->executeUpdate(conn);
}

int BookmarkFolderRepository::Delete(int64_t id, int64_t user_id, chen::IDB::ptr conn)
{
    if (!conn || id <= 0) {
        return -1;
    }
    auto qb = DB::BookmarkFolderInfoDao::newQuery();
    qb->where("id", "=", id)->where("user_id", "=", user_id);
    return qb->executeDelete(conn);
}

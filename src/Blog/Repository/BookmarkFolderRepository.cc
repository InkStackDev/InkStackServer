#include "BookmarkFolderRepository.hpp"

#include <Chen/DB/QueryBuilder.hpp>
#include <Chen/Log/Log.hpp>

static chen::Logger::ptr logger = LOG_ROOT();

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
        ERROR(logger) << "insert bookmark folder failed, user_id=" << info->getUserId();
        return false;
    }
    return true;
}

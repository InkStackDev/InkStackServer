#include "MediaFolderRepository.hpp"

#include <Chen/DB/QueryBuilder.hpp>

bool MediaFolderRepository::Get(int64_t id, DB::MediaFolderInfo::ptr& out, chen::IDB::ptr conn)
{
    out.reset();
    if (!conn || id <= 0) {
        return false;
    }
    auto qb = DB::MediaFolderInfoDao::newQuery();
    qb->where("id", "=", id)->where("is_deleted", "=", (int64_t)0)->limit(1);
    std::vector<DB::MediaFolderInfo::ptr> results;
    if (DB::MediaFolderInfoDao::QueryByBuilder(results, qb, conn) != 0 || results.empty()) {
        return false;
    }
    out = results.front();
    return true;
}

bool MediaFolderRepository::GetByPath(const std::string& path, DB::MediaFolderInfo::ptr& out, chen::IDB::ptr conn)
{
    out.reset();
    if (!conn || path.empty()) {
        return false;
    }
    auto qb = DB::MediaFolderInfoDao::newQuery();
    qb->where("path", "=", path)->where("is_deleted", "=", (int64_t)0)->limit(1);
    std::vector<DB::MediaFolderInfo::ptr> results;
    if (DB::MediaFolderInfoDao::QueryByBuilder(results, qb, conn) != 0 || results.empty()) {
        return false;
    }
    out = results.front();
    return true;
}

bool MediaFolderRepository::List(std::vector<DB::MediaFolderInfo::ptr>& out, chen::IDB::ptr conn)
{
    out.clear();
    if (!conn) {
        return false;
    }
    auto qb = DB::MediaFolderInfoDao::newQuery();
    qb->where("is_deleted", "=", (int64_t)0)->orderBy("sort", "ASC")->orderBy("id", "ASC");
    return DB::MediaFolderInfoDao::QueryByBuilder(out, qb, conn) == 0;
}

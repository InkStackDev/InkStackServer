#include "MediaFileRepository.hpp"

#include <Chen/DB/QueryBuilder.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/TimeUtil.hpp>

static chen::Logger::ptr logger = LOG_ROOT();

static void ApplyFilter(chen::QueryBuilder::ptr qb, const MediaFileRepository::Filter& filter)
{
    qb->where("is_deleted", "=", (int64_t)0);
    if (!filter.search.empty()) {
        qb->whereSQL("CONCAT_WS(' ', name, original_name, alt, description) LIKE ?", "%" + filter.search + "%");
    }
    if (filter.type > 0) {
        qb->where("type", "=", (int64_t)filter.type);
    }
    if (filter.folder_id >= 0) {
        qb->where("folder_id", "=", filter.folder_id);
    }
    for (const auto& tag : filter.tags) {
        qb->whereSQL("FIND_IN_SET(?, tags) > 0", tag);
    }
}

bool MediaFileRepository::Get(int64_t id, DB::MediaFileInfo::ptr& out, chen::IDB::ptr conn)
{
    out.reset();
    if (!conn || id <= 0) {
        return false;
    }
    auto qb = DB::MediaFileInfoDao::newQuery();
    qb->where("id", "=", id)->where("is_deleted", "=", (int64_t)0)->limit(1);
    std::vector<DB::MediaFileInfo::ptr> results;
    if (DB::MediaFileInfoDao::QueryByBuilder(results, qb, conn) != 0 || results.empty()) {
        return false;
    }
    out = results.front();
    return true;
}

bool MediaFileRepository::List(
    const Filter& filter,
    int64_t offset,
    int64_t size,
    std::vector<DB::MediaFileInfo::ptr>& out,
    int64_t& total,
    chen::IDB::ptr conn)
{
    out.clear();
    total = 0;
    if (!conn) {
        return false;
    }
    auto qb = DB::MediaFileInfoDao::newQuery();
    ApplyFilter(qb, filter);
    qb->orderBy("id", "DESC");
    if (DB::MediaFileInfoDao::QueryByBuilderPages(
            out, total, qb, static_cast<int32_t>(offset), static_cast<int32_t>(size), conn)
        != 0) {
        return false;
    }
    return true;
}

bool MediaFileRepository::SumSize(const Filter& filter, int64_t& total_size, chen::IDB::ptr conn)
{
    total_size = 0;
    if (!conn) {
        return false;
    }
    auto qb = DB::MediaFileInfoDao::newQuery();
    ApplyFilter(qb, filter);
    qb->selectInt64("COALESCE(SUM(size), 0)", "total_size");
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return false;
    }
    total_size = data->getInt64(0);
    return true;
}

bool MediaFileRepository::Update(DB::MediaFileInfo::ptr info, chen::IDB::ptr conn)
{
    if (!info || !conn) {
        return false;
    }
    info->setUpdateTime(chen::TimeUtil::GetCurrentSec());
    if (DB::MediaFileInfoDao::Update(info, conn) != 0) {
        ERROR(logger) << "update media file failed, id=" << info->getId();
        return false;
    }
    return true;
}

int MediaFileRepository::SoftDelete(const std::vector<int64_t>& ids, chen::IDB::ptr conn)
{
    if (!conn || ids.empty()) {
        return 0;
    }
    auto count_qb = DB::MediaFileInfoDao::newQuery();
    count_qb->select("COUNT(*) AS cnt")->whereIn("id", ids)->where("is_deleted", "=", (int64_t)0);
    auto data = count_qb->executeQuery(conn);
    if (!data || !data->next()) {
        return -1;
    }
    const int64_t matched = data->getInt64(0);
    if (matched == 0) {
        return 0;
    }
    auto qb = DB::MediaFileInfoDao::newQuery();
    qb->set("is_deleted", (int64_t)1)
        ->set("update_time", chen::TimeUtil::GetCurrentSec())
        ->whereIn("id", ids)
        ->where("is_deleted", "=", (int64_t)0);
    if (qb->executeUpdate(conn) != 0) {
        return -1;
    }
    return static_cast<int>(matched);
}

int64_t MediaFileRepository::CountByFolder(int64_t folder_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return 0;
    }
    auto qb = DB::MediaFileInfoDao::newQuery();
    qb->select("COUNT(*) AS cnt")->where("folder_id", "=", folder_id)->where("is_deleted", "=", (int64_t)0);
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return 0;
    }
    return data->getInt64(0);
}

int64_t MediaFileRepository::SizeByFolder(int64_t folder_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return 0;
    }
    auto qb = DB::MediaFileInfoDao::newQuery();
    qb->selectInt64("COALESCE(SUM(size), 0)", "total_size")
        ->where("folder_id", "=", folder_id)
        ->where("is_deleted", "=", (int64_t)0);
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return 0;
    }
    return data->getInt64(0);
}

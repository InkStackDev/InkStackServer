#include "BookmarkRepository.hpp"

#include <Chen/DB/QueryBuilder.hpp>
#include <Chen/Log/Log.hpp>

bool BookmarkRepository::Get(
    int64_t user_id,
    int64_t article_id,
    int64_t folder_id,
    DB::BookmarkInfo::ptr& out,
    chen::IDB::ptr conn)
{
    out.reset();
    if (!conn) {
        return false;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->where("user_id", "=", user_id)
        ->where("article_id", "=", article_id)
        ->where("folder_id", "=", folder_id)
        ->limit(1);
    std::vector<DB::BookmarkInfo::ptr> results;
    if (DB::BookmarkInfoDao::QueryByBuilder(results, qb, conn) != 0 || results.empty()) {
        return false;
    }
    out = results.front();
    return true;
}

bool BookmarkRepository::Insert(DB::BookmarkInfo::ptr info, chen::IDB::ptr conn)
{
    if (!info || !conn) {
        return false;
    }
    if (DB::BookmarkInfoDao::Insert(info, conn) != 0) {
        ERROR(LOG_ROOT()) << "insert bookmark failed, user_id=" << info->getUserId()
                          << " article_id=" << info->getArticleId() << " folder_id=" << info->getFolderId();
        return false;
    }
    return true;
}

int BookmarkRepository::Delete(int64_t user_id, int64_t article_id, int64_t folder_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return -1;
    }
    auto count_qb = DB::BookmarkInfoDao::newQuery();
    count_qb->select("COUNT(*) AS cnt")->where("user_id", "=", user_id)->where("article_id", "=", article_id);
    if (folder_id > 0) {
        count_qb->where("folder_id", "=", folder_id);
    }
    auto data = count_qb->executeQuery(conn);
    if (!data || !data->next()) {
        return -1;
    }
    const int64_t matched = data->getInt64(0);
    if (matched == 0) {
        return 0;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->where("user_id", "=", user_id)->where("article_id", "=", article_id);
    if (folder_id > 0) {
        qb->where("folder_id", "=", folder_id);
    }
    if (qb->executeDelete(conn) != 0) {
        return -1;
    }
    return static_cast<int>(matched);
}

int BookmarkRepository::DeleteExact(int64_t user_id, int64_t article_id, int64_t folder_id, chen::IDB::ptr conn)
{
    if (!conn || folder_id < 0) {
        return -1;
    }
    auto count_qb = DB::BookmarkInfoDao::newQuery();
    count_qb->select("COUNT(*) AS cnt")
        ->where("user_id", "=", user_id)
        ->where("article_id", "=", article_id)
        ->where("folder_id", "=", folder_id);
    auto data = count_qb->executeQuery(conn);
    if (!data || !data->next()) {
        return -1;
    }
    const int64_t matched = data->getInt64(0);
    if (matched == 0) {
        return 0;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->where("user_id", "=", user_id)->where("article_id", "=", article_id)->where("folder_id", "=", folder_id);
    if (qb->executeDelete(conn) != 0) {
        return -1;
    }
    return static_cast<int>(matched);
}

int64_t BookmarkRepository::CountByUserArticle(int64_t user_id, int64_t article_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return 0;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->select("COUNT(*) AS cnt")->where("user_id", "=", user_id)->where("article_id", "=", article_id);
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return 0;
    }
    return data->getInt64(0);
}

int64_t BookmarkRepository::CountByFolder(int64_t folder_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return 0;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->select("COUNT(DISTINCT article_id) AS cnt")->where("folder_id", "=", folder_id);
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return 0;
    }
    return data->getInt64(0);
}

int64_t BookmarkRepository::CountDistinctArticles(int64_t user_id, int64_t folder_id, chen::IDB::ptr conn)
{
    if (!conn) {
        return 0;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->select("COUNT(DISTINCT article_id) AS cnt")->where("user_id", "=", user_id);
    if (folder_id > 0) {
        qb->where("folder_id", "=", folder_id);
    }
    auto data = qb->executeQuery(conn);
    if (!data || !data->next()) {
        return 0;
    }
    return data->getInt64(0);
}

bool BookmarkRepository::ListDistinctArticles(
    int64_t user_id,
    int64_t folder_id,
    int64_t offset,
    int64_t size,
    std::vector<std::pair<int64_t, int64_t>>& out,
    chen::IDB::ptr conn)
{
    out.clear();
    if (!conn) {
        return false;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->select("article_id, UNIX_TIMESTAMP(MAX(create_time)) AS bookmarked_at")->where("user_id", "=", user_id);
    if (folder_id > 0) {
        qb->where("folder_id", "=", folder_id);
    }
    qb->groupBy("article_id")->orderBy("bookmarked_at", "DESC")->limit(size)->offset(offset);
    auto data = qb->executeQuery(conn);
    if (!data) {
        return false;
    }
    while (data->next()) {
        out.emplace_back(data->getInt64(0), data->getInt64(1));
    }
    return true;
}

bool BookmarkRepository::ListByFolder(
    int64_t user_id,
    int64_t folder_id,
    std::vector<DB::BookmarkInfo::ptr>& out,
    chen::IDB::ptr conn)
{
    out.clear();
    if (!conn || folder_id <= 0) {
        return false;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->where("user_id", "=", user_id)
        ->where("folder_id", "=", folder_id)
        ->orderBy("create_time", "ASC")
        ->orderBy("id", "ASC");
    return DB::BookmarkInfoDao::QueryByBuilder(out, qb, conn) == 0;
}

int BookmarkRepository::DeleteByFolder(int64_t user_id, int64_t folder_id, chen::IDB::ptr conn)
{
    if (!conn || folder_id <= 0) {
        return -1;
    }
    auto qb = DB::BookmarkInfoDao::newQuery();
    qb->where("user_id", "=", user_id)->where("folder_id", "=", folder_id);
    return qb->executeDelete(conn);
}

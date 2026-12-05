#include "ReadLaterService.hpp"

#include "../Domain/ArticleTypes.hpp"
#include "../Repository/ArticleRepository.hpp"
#include "../Repository/ReadLaterRepository.hpp"
#include "../Util/Util.hpp"
#include "ArticleQueryService.hpp"

#include <Chen/Log/Log.hpp>
#include <Chen/Util/TimeUtil.hpp>

static chen::Logger::ptr logger = LOG_ROOT();

ReadLaterService::Code ReadLaterService::List(
    int64_t user_id,
    int64_t offset,
    int64_t size,
    std::vector<Item>& out,
    int64_t& total)
{
    out.clear();
    total = 0;
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    total = ReadLaterRepository::CountByUser(user_id, db);
    std::vector<DB::ReadLaterInfo::ptr> rows;
    if (!ReadLaterRepository::ListByUser(user_id, offset, size, rows, db)) {
        return Code::DbError;
    }
    for (const auto& row : rows) {
        ArticleQueryService::ListItem article;
        if (!ArticleQueryService::GetListItem(row->getArticleId(), article)) {
            continue;
        }
        Item item;
        item.article_id = row->getArticleId();
        item.title = article.title;
        item.summary = article.summary;
        item.author = article.author;
        item.category = article.categories.empty() ? "" : article.categories.front().name;
        item.cover = "";
        item.date = article.publish_time;
        item.views = article.views;
        item.added_at = row->getCreateTime();
        item.is_read = row->getIsRead() != 0;
        out.push_back(std::move(item));
    }
    return Code::Ok;
}

ReadLaterService::Code ReadLaterService::Add(int64_t user_id, int64_t article_id, bool& is_read_later)
{
    is_read_later = false;
    if (article_id <= 0) {
        return Code::Invalid;
    }
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    auto article = ArticleRepository::Get(article_id, db);
    if (!article || article->getIsDeleted() || article->getState() != ArticleStatus::PUBLISHED) {
        return Code::NotFound;
    }

    DB::ReadLaterInfo::ptr existing;
    if (ReadLaterRepository::Get(user_id, article_id, existing, db)) {
        is_read_later = true;
        return Code::Ok;
    }
    const int64_t now = chen::TimeUtil::GetCurrentSec();
    auto info = std::make_shared<DB::ReadLaterInfo>();
    info->setUserId(user_id);
    info->setArticleId(article_id);
    info->setIsRead(0);
    info->setCreateTime(now);
    info->setUpdateTime(now);
    if (!ReadLaterRepository::Insert(info, db)) {
        return Code::DbError;
    }
    is_read_later = true;
    return Code::Ok;
}

ReadLaterService::Code ReadLaterService::SetRead(int64_t user_id, int64_t article_id, bool is_read)
{
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    DB::ReadLaterInfo::ptr info;
    if (!ReadLaterRepository::Get(user_id, article_id, info, db)) {
        return Code::NotFound;
    }
    info->setIsRead(is_read ? 1 : 0);
    info->setUpdateTime(chen::TimeUtil::GetCurrentSec());
    if (!ReadLaterRepository::Update(info, db)) {
        return Code::DbError;
    }
    return Code::Ok;
}

ReadLaterService::Code ReadLaterService::Remove(int64_t user_id, int64_t article_id, int& removed)
{
    removed = 0;
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    int rows = ReadLaterRepository::Delete(user_id, article_id, db);
    if (rows < 0) {
        return Code::DbError;
    }
    removed = rows;
    return rows > 0 ? Code::Ok : Code::NotFound;
}

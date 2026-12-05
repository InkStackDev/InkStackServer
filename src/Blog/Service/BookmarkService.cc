#include "BookmarkService.hpp"

#include "../Domain/ArticleTypes.hpp"
#include "../Repository/ArticleRelRepository.hpp"
#include "../Repository/ArticleRepository.hpp"
#include "../Repository/BookmarkFolderRepository.hpp"
#include "../Repository/BookmarkRepository.hpp"
#include "../Repository/LabelRepository.hpp"
#include "../Util/Util.hpp"
#include "ArticleCounterService.hpp"
#include "ArticleQueryService.hpp"

#include <Chen/Log/Log.hpp>
#include <Chen/Util/TimeUtil.hpp>

static chen::Logger::ptr logger = LOG_ROOT();

static void FillTags(std::vector<std::string>& tags, int64_t article_id, chen::IDB::ptr db)
{
    tags.clear();
    std::vector<DB::ArticleLabelRelInfo::ptr> rels;
    ArticleLabelRelRepository::ListByArticle(rels, article_id, true, db);
    for (const auto& rel : rels) {
        auto label = LabelRepository::Get(rel->getLabelId(), db);
        if (!label || label->getIsDeleted()) {
            continue;
        }
        tags.push_back(label->getName());
    }
}

BookmarkService::Code BookmarkService::ListFolders(int64_t user_id, std::vector<FolderSummary>& out)
{
    out.clear();
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    FolderSummary all;
    all.id = 0;
    all.name = "";
    all.is_default = true;
    all.article_count = BookmarkRepository::CountDistinctArticles(user_id, 0, db);
    out.push_back(std::move(all));

    std::vector<DB::BookmarkFolderInfo::ptr> folders;
    if (!BookmarkFolderRepository::ListByUser(user_id, folders, db)) {
        return Code::DbError;
    }
    for (const auto& folder : folders) {
        FolderSummary item;
        item.id = folder->getId();
        item.name = folder->getName();
        item.article_count = BookmarkRepository::CountByFolder(folder->getId(), db);
        item.is_default = false;
        out.push_back(std::move(item));
    }
    return Code::Ok;
}

BookmarkService::Code BookmarkService::ListBookmarks(
    int64_t user_id,
    int64_t folder_id,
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
    if (folder_id > 0) {
        DB::BookmarkFolderInfo::ptr folder;
        if (!BookmarkFolderRepository::Get(folder_id, folder, db)) {
            return Code::NotFound;
        }
        if (folder->getUserId() != user_id) {
            return Code::NotFound;
        }
    }

    total = BookmarkRepository::CountDistinctArticles(user_id, folder_id, db);
    std::vector<std::pair<int64_t, int64_t>> rows;
    if (!BookmarkRepository::ListDistinctArticles(user_id, folder_id, offset, size, rows, db)) {
        return Code::DbError;
    }
    for (const auto& [article_id, bookmarked_at] : rows) {
        ArticleQueryService::ListItem article;
        if (!ArticleQueryService::GetListItem(article_id, article)) {
            continue;
        }
        Item item;
        item.id = article.id;
        item.title = article.title;
        item.summary = article.summary;
        item.author = article.author;
        item.category = article.categories.empty() ? "" : article.categories.front().name;
        item.cover = "";
        item.date = article.publish_time;
        item.views = article.views;
        item.likes = article.praise;
        item.bookmarked_at = bookmarked_at;
        FillTags(item.tags, article_id, db);
        out.push_back(std::move(item));
    }
    return Code::Ok;
}

BookmarkService::Code BookmarkService::AddBookmark(int64_t user_id, int64_t article_id, int64_t folder_id)
{
    if (article_id <= 0 || folder_id < 0) {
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
    if (folder_id > 0) {
        DB::BookmarkFolderInfo::ptr folder;
        if (!BookmarkFolderRepository::Get(folder_id, folder, db) || folder->getUserId() != user_id) {
            return Code::Invalid;
        }
    }

    DB::BookmarkInfo::ptr existing;
    if (BookmarkRepository::Get(user_id, article_id, folder_id, existing, db)) {
        return Code::Ok;
    }

    const bool first = BookmarkRepository::CountByUserArticle(user_id, article_id, db) == 0;
    auto info = std::make_shared<DB::BookmarkInfo>();
    info->setUserId(user_id);
    info->setArticleId(article_id);
    info->setFolderId(folder_id);
    info->setCreateTime(chen::TimeUtil::GetCurrentSec());
    if (!BookmarkRepository::Insert(info, db)) {
        return Code::DbError;
    }
    if (first && !ArticleCounterService::IncFavorites(article_id, "", user_id)) {
        WARN(logger) << "sync favorite counter failed, article_id=" << article_id << " user_id=" << user_id;
    }
    return Code::Ok;
}

BookmarkService::Code BookmarkService::RemoveBookmark(
    int64_t user_id,
    int64_t article_id,
    int64_t folder_id,
    int& removed)
{
    removed = 0;
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    int rows = BookmarkRepository::Delete(user_id, article_id, folder_id, db);
    if (rows < 0) {
        return Code::DbError;
    }
    removed = rows;
    if (rows == 0) {
        return Code::NotFound;
    }
    if (BookmarkRepository::CountByUserArticle(user_id, article_id, db) == 0) {
        if (!ArticleCounterService::DecFavorites(article_id, "", user_id)) {
            WARN(logger) << "sync favorite counter failed, article_id=" << article_id << " user_id=" << user_id;
        }
    }
    return Code::Ok;
}

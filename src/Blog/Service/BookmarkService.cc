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
#include <Chen/Util/StringUtil.hpp>
#include <Chen/Util/TimeUtil.hpp>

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

static const int64_t kMaxBookmarkFolders = 50;
static const size_t kMaxBookmarkFolderNameLength = 64;

/**
 * @brief 校验并规范化收藏夹名称
 * @details 去掉首尾空白，限制 64 个 UTF-8 字符，禁止控制字符。
 */
static bool NormalizeFolderName(const std::string& input, std::string& out)
{
    out = chen::StringUtil::Trim(input, " \t\r\n");
    if (out.empty()) {
        return false;
    }
    size_t chars = 0;
    for (unsigned char ch : out) {
        if (ch < 0x20 || ch == 0x7F) {
            return false;
        }
        if ((ch & 0xC0) != 0x80) {
            ++chars;
        }
    }
    return chars <= kMaxBookmarkFolderNameLength;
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
        WARN(LOG_ROOT()) << "sync favorite counter failed, article_id=" << article_id << " user_id=" << user_id;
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
            WARN(LOG_ROOT()) << "sync favorite counter failed, article_id=" << article_id << " user_id=" << user_id;
        }
    }
    return Code::Ok;
}

BookmarkService::Code BookmarkService::CreateFolder(int64_t user_id, const std::string& name, FolderSummary& out)
{
    std::string normalized;
    if (!NormalizeFolderName(name, normalized)) {
        return Code::NameInvalid;
    }
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    if (BookmarkFolderRepository::CountByUser(user_id, db) >= kMaxBookmarkFolders) {
        return Code::LimitReached;
    }
    if (BookmarkFolderRepository::ExistsName(user_id, normalized, 0, db)) {
        return Code::NameExists;
    }

    auto info = std::make_shared<DB::BookmarkFolderInfo>();
    info->setUserId(user_id);
    info->setName(normalized);
    info->setSort(BookmarkFolderRepository::NextSort(user_id, db));
    if (!BookmarkFolderRepository::Insert(info, db)) {
        if (BookmarkFolderRepository::ExistsName(user_id, normalized, 0, db)) {
            return Code::NameExists;
        }
        return Code::DbError;
    }

    out.id = info->getId();
    out.name = normalized;
    out.article_count = 0;
    out.is_default = false;
    return Code::Ok;
}

BookmarkService::Code BookmarkService::RenameFolder(
    int64_t user_id,
    int64_t folder_id,
    const std::string& name,
    FolderSummary& out)
{
    if (folder_id <= 0) {
        return Code::NotFound;
    }
    std::string normalized;
    if (!NormalizeFolderName(name, normalized)) {
        return Code::NameInvalid;
    }
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }

    DB::BookmarkFolderInfo::ptr folder;
    if (!BookmarkFolderRepository::Get(folder_id, folder, db) || folder->getUserId() != user_id) {
        return Code::NotFound;
    }
    if (BookmarkFolderRepository::ExistsName(user_id, normalized, folder_id, db)) {
        return Code::NameExists;
    }
    if (BookmarkFolderRepository::UpdateName(folder_id, user_id, normalized, db) != 0) {
        return Code::DbError;
    }

    out.id = folder_id;
    out.name = normalized;
    out.article_count = BookmarkRepository::CountByFolder(folder_id, db);
    out.is_default = false;
    return Code::Ok;
}

BookmarkService::Code BookmarkService::DeleteFolder(int64_t user_id, int64_t folder_id, int64_t& moved)
{
    moved = 0;
    if (folder_id <= 0) {
        return Code::NotFound;
    }
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }

    DB::BookmarkFolderInfo::ptr folder;
    if (!BookmarkFolderRepository::Get(folder_id, folder, db) || folder->getUserId() != user_id) {
        return Code::NotFound;
    }

    std::vector<DB::BookmarkInfo::ptr> rows;
    if (!BookmarkRepository::ListByFolder(user_id, folder_id, rows, db)) {
        return Code::DbError;
    }

    // 先把夹内收藏复制到「未归类」，全部成功后再删原记录，避免删除中途失败导致收藏丢失。
    for (const auto& row : rows) {
        DB::BookmarkInfo::ptr existing;
        if (BookmarkRepository::Get(user_id, row->getArticleId(), 0, existing, db)) {
            continue;
        }
        auto copy = std::make_shared<DB::BookmarkInfo>();
        copy->setUserId(user_id);
        copy->setArticleId(row->getArticleId());
        copy->setFolderId(0);
        copy->setCreateTime(row->getCreateTime());
        if (!BookmarkRepository::Insert(copy, db)) {
            if (!BookmarkRepository::Get(user_id, row->getArticleId(), 0, existing, db)) {
                return Code::DbError;
            }
        }
    }

    if (BookmarkRepository::DeleteByFolder(user_id, folder_id, db) != 0) {
        return Code::DbError;
    }
    if (BookmarkFolderRepository::Delete(folder_id, user_id, db) != 0) {
        return Code::DbError;
    }
    moved = static_cast<int64_t>(rows.size());
    return Code::Ok;
}

BookmarkService::Code BookmarkService::MoveBookmark(
    int64_t user_id,
    int64_t article_id,
    int64_t from_folder_id,
    int64_t to_folder_id,
    int64_t& moved)
{
    moved = 0;
    if (article_id <= 0 || from_folder_id < 0 || to_folder_id < 0) {
        return Code::Invalid;
    }
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }

    if (from_folder_id > 0) {
        DB::BookmarkFolderInfo::ptr folder;
        if (!BookmarkFolderRepository::Get(from_folder_id, folder, db) || folder->getUserId() != user_id) {
            return Code::Invalid;
        }
    }
    if (to_folder_id > 0) {
        DB::BookmarkFolderInfo::ptr folder;
        if (!BookmarkFolderRepository::Get(to_folder_id, folder, db) || folder->getUserId() != user_id) {
            return Code::Invalid;
        }
    }

    DB::BookmarkInfo::ptr source;
    if (!BookmarkRepository::Get(user_id, article_id, from_folder_id, source, db)) {
        return Code::NotFound;
    }
    if (from_folder_id == to_folder_id) {
        return Code::Ok;
    }

    DB::BookmarkInfo::ptr target;
    if (!BookmarkRepository::Get(user_id, article_id, to_folder_id, target, db)) {
        auto copy = std::make_shared<DB::BookmarkInfo>();
        copy->setUserId(user_id);
        copy->setArticleId(article_id);
        copy->setFolderId(to_folder_id);
        copy->setCreateTime(source->getCreateTime());
        if (!BookmarkRepository::Insert(copy, db)) {
            if (!BookmarkRepository::Get(user_id, article_id, to_folder_id, target, db)) {
                return Code::DbError;
            }
        }
    }

    if (BookmarkRepository::DeleteExact(user_id, article_id, from_folder_id, db) < 0) {
        return Code::DbError;
    }
    moved = 1;
    return Code::Ok;
}

/**
 * @file BookmarkService.hpp
 * @brief 用户收藏用例
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include <string>
#include <vector>

class BookmarkService {
public:
    struct FolderSummary {
        int64_t id = 0;
        std::string name;
        int64_t article_count = 0;
        bool is_default = false;
    };

    struct Item {
        int64_t id = 0;
        std::string title;
        std::string summary;
        std::string author;
        std::string category;
        std::vector<std::string> tags;
        std::string cover;
        int64_t date = 0;
        int64_t views = 0;
        int64_t likes = 0;
        int64_t bookmarked_at = 0;
    };

    enum class Code {
        Ok,
        NotFound,
        Invalid,
        DbError,
        NameInvalid,
        NameExists,
        LimitReached
    };

    static Code ListFolders(int64_t user_id, std::vector<FolderSummary>& out);

    static Code CreateFolder(int64_t user_id, const std::string& name, FolderSummary& out);

    static Code RenameFolder(int64_t user_id, int64_t folder_id, const std::string& name, FolderSummary& out);

    /**
     * @brief 删除收藏夹，夹内收藏移动到未归类（folder_id=0）
     * @param moved 移动到未归类的收藏记录数
     */
    static Code DeleteFolder(int64_t user_id, int64_t folder_id, int64_t& moved);

    static Code ListBookmarks(
        int64_t user_id,
        int64_t folder_id,
        int64_t offset,
        int64_t size,
        std::vector<Item>& out,
        int64_t& total);

    static Code AddBookmark(int64_t user_id, int64_t article_id, int64_t folder_id);

    /**
     * @brief 将收藏从 from_folder_id 转移到 to_folder_id（0 表示未归类）
     * @param moved 1 表示发生移动，0 表示源记录不存在
     */
    static Code MoveBookmark(
        int64_t user_id,
        int64_t article_id,
        int64_t from_folder_id,
        int64_t to_folder_id,
        int64_t& moved);

    static Code RemoveBookmark(int64_t user_id, int64_t article_id, int64_t folder_id, int& removed);
};

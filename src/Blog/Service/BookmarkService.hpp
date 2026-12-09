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
        DbError
    };

    static Code ListFolders(int64_t user_id, std::vector<FolderSummary>& out);

    static Code ListBookmarks(
        int64_t user_id,
        int64_t folder_id,
        int64_t offset,
        int64_t size,
        std::vector<Item>& out,
        int64_t& total);

    static Code AddBookmark(int64_t user_id, int64_t article_id, int64_t folder_id);

    static Code RemoveBookmark(int64_t user_id, int64_t article_id, int64_t folder_id, int& removed);
};

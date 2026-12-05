/**
 * @file MediaService.hpp
 * @brief 媒体库用例
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include <string>
#include <vector>

class MediaService {
public:
    struct Folder {
        int64_t id = 0;
        std::string name;
        std::string path;
        int64_t parent_id = 0;
        int64_t file_count = 0;
        int64_t size = 0;
        int64_t created_at = 0;
    };

    struct Item {
        int64_t id = 0;
        std::string name;
        std::string original_name;
        int32_t type = 0;
        std::string mime_type;
        int64_t size = 0;
        std::string url;
        std::string thumbnail_url;
        int32_t width = 0;
        int32_t height = 0;
        int32_t duration = 0;
        int64_t author_id = 0;
        std::string author_name;
        int64_t folder_id = 0;
        std::string folder;
        std::vector<std::string> tags;
        std::string alt;
        std::string description;
        int64_t created_at = 0;
        int64_t updated_at = 0;
        int64_t downloads = 0;
        bool is_public = true;
    };

    struct Filter {
        std::string search;
        std::string type;
        std::string folder;
        std::vector<std::string> tags;
    };

    struct UpdateInput {
        bool has_name = false;
        bool has_alt = false;
        bool has_description = false;
        bool has_tags = false;
        bool has_is_public = false;
        std::string name;
        std::string alt;
        std::string description;
        std::vector<std::string> tags;
        bool is_public = true;
    };

    enum class Code {
        Ok,
        NotFound,
        Invalid,
        DbError
    };

    static Code ListFolders(std::vector<Folder>& out);

    static Code List(
        const Filter& filter,
        int64_t offset,
        int64_t size,
        std::vector<Item>& out,
        int64_t& total,
        int64_t& total_size);

    static Code Delete(int64_t media_id, int& deleted);

    static Code BatchDelete(const std::vector<int64_t>& ids, int& deleted);

    static Code Update(int64_t media_id, const UpdateInput& input, int& updated);

    static const char* TypeName(int32_t type);

    static int32_t ParseType(const std::string& type);

    static std::vector<std::string> SplitTags(const std::string& tags);
};

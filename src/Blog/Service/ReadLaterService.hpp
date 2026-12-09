/**
 * @file ReadLaterService.hpp
 * @brief 稍后读用例
 * @author Christins
 * @date 2026-12-05
 * @copyright Apache 2.0
 */
#pragma once

#include <string>
#include <vector>

class ReadLaterService {
public:
    struct Item {
        int64_t article_id = 0;
        std::string title;
        std::string summary;
        std::string author;
        std::string category;
        std::string cover;
        int64_t date = 0;
        int64_t views = 0;
        int64_t added_at = 0;
        bool is_read = false;
    };

    enum class Code {
        Ok,
        NotFound,
        Invalid,
        DbError
    };

    static Code List(int64_t user_id, int64_t offset, int64_t size, std::vector<Item>& out, int64_t& total);

    static Code Add(int64_t user_id, int64_t article_id, bool& is_read_later);

    static Code SetRead(int64_t user_id, int64_t article_id, bool is_read);

    static Code Remove(int64_t user_id, int64_t article_id, int& removed);
};

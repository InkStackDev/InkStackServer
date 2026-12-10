/**
 * @file BookmarkFolderUpdateServlet.hpp
 * @brief 重命名收藏夹
 * @author Christins
 * @date 2026-12-10
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogLoginedServlet.hpp"

#include "../../SessionData.hpp"

class BookmarkFolderUpdateServlet : public BlogLoginedServlet {
public:
    BookmarkFolderUpdateServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

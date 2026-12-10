/**
 * @file BookmarkMoveServlet.hpp
 * @brief 在收藏夹之间转移文章
 * @author Christins
 * @date 2026-12-10
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogLoginedServlet.hpp"

#include "../../SessionData.hpp"

class BookmarkMoveServlet : public BlogLoginedServlet {
public:
    BookmarkMoveServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

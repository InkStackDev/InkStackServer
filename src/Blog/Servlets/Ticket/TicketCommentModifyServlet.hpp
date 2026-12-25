/**
 * @file TicketCommentModifyServlet.hpp
 * @brief 编辑与删除工单评论
 * @author Christins
 * @date 2026-12-21
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogLoginedServlet.hpp"

class TicketCommentModifyServlet : public BlogLoginedServlet {
public:
    TicketCommentModifyServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

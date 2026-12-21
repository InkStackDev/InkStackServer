/**
 * @file TicketCommentsServlet.hpp
 * @brief 工单评论列表与创建
 * @author Christins
 * @date 2026-12-21
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogLoginedServlet.hpp"

class TicketCommentsServlet : public BlogLoginedServlet {
public:
    TicketCommentsServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

/**
 * @file TicketWatchServlet.hpp
 * @brief 关注与取消关注工单
 * @author Christins
 * @date 2026-12-21
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogLoginedServlet.hpp"

class TicketWatchServlet : public BlogLoginedServlet {
public:
    TicketWatchServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

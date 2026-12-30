/**
 * @file TicketActivitiesServlet.hpp
 * @brief 工单活动列表
 * @author Christins
 * @date 2026-12-21
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogLoginedServlet.hpp"

class TicketActivitiesServlet : public BlogLoginedServlet {
public:
    TicketActivitiesServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

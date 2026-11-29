/**
 * @file DashboardWorkbenchServlet.hpp
 * @brief 管理端内容工作台聚合接口
 * @author Christins
 * @date 2026-11-28
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogAdminServlet.hpp"

#include "../../SessionData.hpp"

class DashboardWorkbenchServlet : public BlogAdminServlet {
public:
    DashboardWorkbenchServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

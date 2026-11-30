/**
 * @file MetricsOverviewServlet.hpp
 * @brief 运行指标总览（当前聚合 + 历史点 + 实例摘要）
 * @author Christins
 * @date 2026-11-30
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogAdminServlet.hpp"

#include "../../SessionData.hpp"

class MetricsOverviewServlet : public BlogAdminServlet {
public:
    MetricsOverviewServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

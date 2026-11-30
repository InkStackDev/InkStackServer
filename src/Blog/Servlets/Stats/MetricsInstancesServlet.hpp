/**
 * @file MetricsInstancesServlet.hpp
 * @brief 集群实例指标摘要
 * @author Christins
 * @date 2026-11-30
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogAdminServlet.hpp"

#include "../../SessionData.hpp"

class MetricsInstancesServlet : public BlogAdminServlet {
public:
    MetricsInstancesServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

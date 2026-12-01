/**
 * @file HealthServlet.hpp
 * @brief 进程存活与依赖就绪探针
 * @author Christins
 * @date 2026-12-01
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogServlet.hpp"

/**
 * @brief 存活探针：只确认 HTTP 进程能响应，不访问外部依赖
 */
class HealthzServlet : public BlogServlet {
public:
    typedef std::shared_ptr<HealthzServlet> ptr;
    HealthzServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

/**
 * @brief 就绪探针：检查 Redis、MySQL 是否可用
 * @details 任一依赖不可用时返回 503，供滚动发布和负载均衡摘流使用。
 */
class ReadyzServlet : public BlogServlet {
public:
    typedef std::shared_ptr<ReadyzServlet> ptr;
    ReadyzServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

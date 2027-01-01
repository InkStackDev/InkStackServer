/**
 * @file UserOAuthGithubBindServlet.hpp
 * @brief 已登录用户绑定 GitHub 账户 — 生成绑定 state 并重定向到 GitHub 授权页
 * @author Christins
 * @date 2027-01-01
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogLoginedServlet.hpp"

class UserOAuthGithubBindServlet : public BlogLoginedServlet {
public:
    typedef std::shared_ptr<UserOAuthGithubBindServlet> ptr;
    UserOAuthGithubBindServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

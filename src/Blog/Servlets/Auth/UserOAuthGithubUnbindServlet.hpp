/**
 * @file UserOAuthGithubUnbindServlet.hpp
 * @brief 已登录用户解除 GitHub 账户绑定
 * @author Christins
 * @date 2027-01-01
 * @copyright Apache 2.0
 */
#pragma once

#include "../BlogLoginedServlet.hpp"

class UserOAuthGithubUnbindServlet : public BlogLoginedServlet {
public:
    typedef std::shared_ptr<UserOAuthGithubUnbindServlet> ptr;
    UserOAuthGithubUnbindServlet();

protected:
    int32_t handle(
        chen::http::HttpRequest::ptr request,
        chen::http::HttpResponse::ptr response,
        chen::http::HttpSession::ptr session,
        Result::ptr result) override;
};

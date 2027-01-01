#include "UserOAuthGithubUnbindServlet.hpp"

#include "../../Service/UserOAuthService.hpp"

/// GitHub 平台标识
static const char* kProviderGithub = "github";

UserOAuthGithubUnbindServlet::UserOAuthGithubUnbindServlet()
    : BlogLoginedServlet("UserOAuthGithubUnbindServlet")
{
}

int32_t UserOAuthGithubUnbindServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        int64_t user_id = getUserId(request);
        if (user_id <= 0) {
            result->setErrno(NOT_LOGIN);
            break;
        }
        if (UserOAuthService::Unbind(user_id, kProviderGithub) != 0) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }
        result->setErrno(SUCCESS);
        result->set("github_bound", false);
        result->set("github_login", "");
    } while (0);
    response->setBody(result->toJsonString());
    return 0;
}

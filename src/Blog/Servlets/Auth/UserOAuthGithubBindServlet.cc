#include "UserOAuthGithubBindServlet.hpp"

#include <Chen/DB/Redis.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/StringUtil.hpp>

#include "../../Config/AppConfig.hpp"
#include "../../Config/AuthConfig.hpp"
#include "../../Service/UserService.hpp"
#include "../../Util/Util.hpp"

/// state 有效期（秒），与 GitHub 登录 state 保持一致
static const int kOAuthBindStateTTL = 600;
/// Redis state key 前缀，与 GitHub 登录 state 保持一致
static const char* kOAuthBindStatePrefix = "oauth:github:state:";

UserOAuthGithubBindServlet::UserOAuthGithubBindServlet()
    : BlogLoginedServlet("UserOAuthGithubBindServlet")
{
}

int32_t UserOAuthGithubBindServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        const GithubOAuthConf oauth = GetGithubOAuth();
        std::string client_id = oauth.client_id;
        std::string callback_url = oauth.callback_url;
        if (client_id.empty() || callback_url.empty()) {
            result->setErrno(GITHUB_OAUTH_FAILED);
            break;
        }

        int64_t user_id = getUserId(request);
        if (user_id <= 0) {
            result->setErrno(NOT_LOGIN);
            break;
        }

        std::string redirect = NormalizeRedirectPath(request->getParam("redirect", "/index"));
        std::string state = UserService::GenerateToken();
        std::string state_value = "bind:" + std::to_string(user_id) + ":" + redirect;
        std::string redis_key = std::string(kOAuthBindStatePrefix) + state;
        auto rpy = chen::RedisUtil::Cmd(
            GetRedisPoolName(), "setex %s %d %s", redis_key.c_str(), kOAuthBindStateTTL, state_value.c_str());
        if (!rpy || rpy->type != REDIS_REPLY_STATUS) {
            ERROR(LOG_ROOT()) << "github oauth bind: store state failed, user=" << user_id;
            result->setErrno(GITHUB_OAUTH_FAILED);
            break;
        }

        std::string authorize_url = "https://github.com/login/oauth/authorize?client_id=" + client_id
            + "&redirect_uri=" + chen::StringUtil::UrlEncode(callback_url, false)
            + "&scope=" + chen::StringUtil::UrlEncode("read:user user:email", false) + "&state=" + state;
        response->setRedirect(authorize_url);
    } while (0);
    response->setBody(result->toJsonString());
    return 0;
}

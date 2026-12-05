#include "UserOAuthGithubServlet.hpp"

#include <Chen/Config/Config.hpp>
#include <Chen/DB/Redis.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/StringUtil.hpp>

#include "../../Config/AppConfig.hpp"
#include "../../Config/AuthConfig.hpp"
#include "../../Service/UserService.hpp"
#include "../../Util/Util.hpp"

static chen::Logger::ptr logger = LOG_ROOT();

/// state 有效期（秒）
static const int kOAuthStateTTL = 600;
/// Redis state key 前缀
static const char* kOAuthStatePrefix = "oauth:github:state:";

UserOAuthGithubServlet::UserOAuthGithubServlet()
    : BlogServlet("UserOAuthGithubServlet")
{
}

int32_t UserOAuthGithubServlet::handle(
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

        std::string redirect = NormalizeRedirectPath(request->getParam("redirect", "/index"));

        std::string state = UserService::GenerateToken();
        std::string redisKey = std::string(kOAuthStatePrefix) + state;
        chen::RedisUtil::Cmd(GetRedisPoolName(), "setex %s %d %s", redisKey.c_str(), kOAuthStateTTL, redirect.c_str());

        std::string authorize_url = "https://github.com/login/oauth/authorize?client_id=" + client_id
            + "&redirect_uri=" + chen::StringUtil::UrlEncode(callback_url, false)
            + "&scope=" + chen::StringUtil::UrlEncode("read:user user:email", false) + "&state=" + state;
        response->setRedirect(authorize_url);
    } while (0);
    if (result->getErrno() != 0) {
        response->setBody(result->toJsonString());
    }
    return 0;
}

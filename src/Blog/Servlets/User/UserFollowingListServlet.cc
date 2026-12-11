#include "UserFollowingListServlet.hpp"

#include "../../Service/UserQueryService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

UserFollowingListServlet::UserFollowingListServlet()
    : BlogLoginedServlet("UserFollowingListServlet")
{
}

int32_t UserFollowingListServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        int64_t uid = getUserId(request);
        if (!uid) {
            result->setErrno(NOT_LOGIN);
            break;
        }

        int64_t target_uid = request->getParamAs<int64_t>("user_id", uid);
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }

        std::vector<UserQueryService::FollowUser> users;
        int64_t total = 0;
        if (!UserQueryService::ListFollowing(
                target_uid, static_cast<int32_t>(page.offset()), page.size, users, total)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value arr(Json::arrayValue);
        for (const auto& user : users) {
            Json::Value item;
            item["id"] = user.id;
            item["name"] = user.name;
            item["account"] = user.account;
            item["avatar"] = user.avatar;
            item["bio"] = user.bio;
            item["following_count"] = user.following_count;
            item["follower_count"] = user.follower_count;
            item["create_time"] = user.create_time;
            arr.append(item);
        }

        result->setErrno(SUCCESS);
        FillPageData(result, page, total, arr);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

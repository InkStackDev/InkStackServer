#include "UserMutualFollowingListServlet.hpp"

#include "../../Service/UserQueryService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

#include <Chen/Util/StringUtil.hpp>

UserMutualFollowingListServlet::UserMutualFollowingListServlet()
    : BlogLoginedServlet("UserMutualFollowingListServlet")
{
}

int32_t UserMutualFollowingListServlet::handle(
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

        std::string keyword = chen::StringUtil::Trim(request->getParam("keyword"));
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }

        std::vector<UserQueryService::Brief> users;
        int64_t total = 0;
        if (!UserQueryService::ListMutual(uid, keyword, static_cast<int32_t>(page.offset()), page.size, users, total)) {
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
            arr.append(item);
        }

        result->setErrno(SUCCESS);
        FillPageData(result, page, total, arr);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

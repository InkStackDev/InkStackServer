#include "UserAdminListsServlet.hpp"

#include "../../Service/AdminUserService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

UserAdminListsServlet::UserAdminListsServlet()
    : BlogAdminServlet("UserAdminListsServlet")
{
}

int32_t UserAdminListsServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }
        int32_t role = request->getParamAs<int32_t>("role", -1);
        int32_t state = request->getParamAs<int32_t>("state", -1);
        int32_t days = request->getParamAs<int32_t>("days", 0);

        std::vector<AdminUserService::ListItem> users;
        uint64_t total = 0;
        if (!AdminUserService::List(
                static_cast<uint64_t>(page.offset()), static_cast<uint64_t>(page.size), role, state, days, users,
                total)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list;
        for (const auto& user : users) {
            Json::Value item;
            item["id"] = user.id;
            item["name"] = user.name;
            item["email"] = user.email;
            item["avatar"] = user.avatar;
            item["role"] = user.role;
            item["state"] = user.state;
            item["create_time"] = user.create_time;
            item["login_time"] = user.login_time;
            item["article_count"] = user.article_count;
            item["comment_count"] = user.comment_count;
            list.append(item);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

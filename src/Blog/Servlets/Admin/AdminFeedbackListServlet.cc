#include "AdminFeedbackListServlet.hpp"

#include <json/json.h>

#include "../../Service/FeedbackService.hpp"
#include "../../Service/UserQueryService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

#include <Chen/Log/Log.hpp>


AdminFeedbackListServlet::AdminFeedbackListServlet()
    : BlogAdminServlet("AdminFeedbackListServlet")
{
}

int32_t AdminFeedbackListServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {

        std::string type = request->getParam("type");
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }

        std::vector<DB::UserFeedbackInfo::ptr> infos;
        int64_t total = 0;

        if (!FeedbackService::List(infos, type, page.page, page.size, total)) {
            result->setErrno(DB_OPERATION_FAILED, "query feedbacks failed");
            break;
        }

        Json::Value list(Json::arrayValue);
        for (auto& i : infos) {
            Json::Value v;
            v["id"] = std::to_string(i->getId());
            v["type"] = i->getType();
            v["content"] = i->getContent();
            v["contact"] = i->getContact();
            v["created_at"] = static_cast<int64_t>(i->getCreateTime() * 1000);

            int64_t user_id = i->getUserId();
            v["user_id"] = user_id;
            UserQueryService::Brief user;
            UserQueryService::GetUserBrief(user_id, user);
            v["user_name"] = user.name;
            v["user_avatar"] = user.avatar;

            list.append(v);
        }

        FillPageData(result, page, total, list);
        result->setErrno(SUCCESS);
    } while (0);
    response->setBody(result->toJsonString());
    return 0;
}

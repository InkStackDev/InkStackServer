#include "NotificationListServlet.hpp"

#include "../../Service/NotificationService.hpp"
#include "../../Service/UserQueryService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

#include <charconv>
#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

static int64_t NotificationParamInt64(const Json::Value& params, const char* key)
{
    const Json::Value& value = params[key];
    if (value.isInt64() || value.isUInt64() || value.isInt() || value.isUInt()) {
        return value.asInt64();
    }
    if (!value.isString()) {
        return 0;
    }
    const std::string text = value.asString();
    if (text.empty()) {
        return 0;
    }
    int64_t result = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    auto parsed = std::from_chars(begin, end, result);
    if (parsed.ec != std::errc() || parsed.ptr != end) {
        return 0;
    }
    return result;
}

NotificationListServlet::NotificationListServlet()
    : BlogLoginedServlet("NotificationListServlet")
{
}

int32_t NotificationListServlet::handle(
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

        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }
        std::string type = request->getParam("type");

        std::vector<DB::NotificationInfo::ptr> notifications;
        if (!NotificationService::ListByUser(
                notifications, uid, static_cast<uint64_t>(page.offset()), static_cast<uint64_t>(page.size), type)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value arr(Json::arrayValue);
        for (const auto& n : notifications) {
            Json::Value item;
            item["id"] = n->getId();
            item["title"] = n->getTitle();
            item["content"] = n->getContent();
            item["title_id"] = n->getTitleId();
            item["content_id"] = n->getContentId();
            Json::Value params(Json::objectValue);
            if (!n->getParams().empty()) {
                chen::JsonUtil::FromString(params, n->getParams());
            }
            item["params"] = params;
            item["type"] = n->getType();

            int64_t sender_id = n->getSenderId();
            item["sender_id"] = sender_id;

            UserQueryService::Brief sender;
            UserQueryService::GetUserBrief(sender_id, sender);
            item["sender_name"] = sender.name;
            item["sender_avatar"] = sender.avatar;

            const std::string& item_type = n->getType();
            int64_t target_id = n->getArticleId();
            bool is_ticket_notification =
                item_type == "ticket_comment" || item_type == "ticket_mention" || item_type == "ticket_status_changed";
            if (is_ticket_notification) {
                std::string ticket_type = params["ticket_type"].asString();
                int64_t ticket_id = NotificationParamInt64(params, "ticket_id");
                if (ticket_id <= 0) {
                    ticket_id = target_id;
                }
                item["ticket_type"] = ticket_type;
                item["ticket_id"] = ticket_id;
                item["org_id"] = NotificationParamInt64(params, "org_id");
                item["comment_id"] = n->getCommentId();
                item["link"] = params["link"].asString();
            } else if (item_type == "bug_assigned") {
                item["bug_id"] = target_id;
            } else if (item_type == "task_assigned") {
                item["task_id"] = target_id;
            } else if (item_type == "requirement_assigned") {
                item["requirement_id"] = target_id;
            } else if (item_type == "assignment_submitted" || item_type == "assignment_created") {
                item["assignment_id"] = target_id;
            } else if (item_type == "org_apply_approved") {
                item["org_id"] = target_id;
            } else if (item_type == "org_apply_request") {
                item["apply_id"] = target_id;
            } else {
                item["article_id"] = target_id;
                item["comment_id"] = n->getCommentId();
            }

            item["is_read"] = n->getIsRead();
            item["create_time"] = n->getCreateTime();
            arr.append(item);
        }

        result->setErrno(SUCCESS);
        FillPageData(result, page, NotificationService::CountByUser(uid, type), arr);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

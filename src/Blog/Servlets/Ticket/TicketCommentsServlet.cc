#include "TicketCommentsServlet.hpp"

#include "../../Service/TicketCollaborationService.hpp"
#include "../../Util/Pagination.hpp"
#include "TicketServletHelper.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

TicketCommentsServlet::TicketCommentsServlet()
    : BlogLoginedServlet("TicketCommentsServlet")
{
}

int32_t TicketCommentsServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        std::string type = request->getParam("ticket_type");
        int64_t ticket_id = request->getParamAs<int64_t>("ticket_id", 0);
        if (type.empty() || ticket_id <= 0) {
            result->setErrno(PARAM_MISSING);
            break;
        }
        Viewer viewer = getViewer(request);
        if (!viewer.valid()) {
            result->setErrno(NOT_LOGIN);
            break;
        }

        if (request->getMethod() == chen::http::HttpMethod::GET) {
            PageRequest page;
            if (!ParsePageRequest(request, page, result)) {
                break;
            }
            std::vector<TicketCommentView> views;
            int64_t total = 0;
            auto rt = TicketCollaborationService::ListComments(
                viewer, type, ticket_id, static_cast<int32_t>(page.offset()), page.size, views, total);
            if (rt != TicketCollaborationService::Result::Ok) {
                SetTicketCollaborationError(result, rt, type);
                break;
            }
            bool can_delete_any = false;
            if (!views.empty() && views.front().comment) {
                can_delete_any =
                    TicketCollaborationService::CanDeleteAnyComment(viewer, views.front().comment->getOrgId());
            }
            Json::Value list(Json::arrayValue);
            for (const auto& view : views) {
                list.append(BuildTicketCommentJson(view, viewer, can_delete_any));
            }
            FillPageData(result, page, total, list);
            break;
        }

        if (request->getMethod() != chen::http::HttpMethod::POST) {
            result->setErrno(METHOD_NOT_ALLOWED);
            break;
        }
        Json::Value body;
        if (!chen::JsonUtil::FromString(body, request->getBody()) || !body.isObject() || !body["content"].isString()) {
            result->setErrno(PARAM_INVALID);
            break;
        }
        TicketCommentInput input;
        input.content = body["content"].asString();
        if (body.isMember("reply_to_id")) {
            if (!body["reply_to_id"].isNumeric()) {
                result->setErrno(PARAM_INVALID);
                break;
            }
            input.reply_to_id = body["reply_to_id"].asInt64();
            if (input.reply_to_id < 0) {
                result->setErrno(PARAM_INVALID);
                break;
            }
        }
        if (body.isMember("mentioned_user_ids")) {
            if (!body["mentioned_user_ids"].isArray()) {
                result->setErrno(PARAM_INVALID);
                break;
            }
            for (const auto& item : body["mentioned_user_ids"]) {
                if (!item.isNumeric() || item.asInt64() <= 0) {
                    result->setErrno(PARAM_INVALID);
                    break;
                }
                input.mentioned_user_ids.push_back(item.asInt64());
            }
            if (result->getErrno() != 0) {
                break;
            }
        }
        TicketCommentView view;
        auto rt = TicketCollaborationService::CreateComment(viewer, type, ticket_id, input, view);
        if (rt != TicketCollaborationService::Result::Ok) {
            SetTicketCollaborationError(result, rt, type);
            break;
        }
        bool can_delete_any = false;
        if (view.comment) {
            can_delete_any = TicketCollaborationService::CanDeleteAnyComment(viewer, view.comment->getOrgId());
        }
        Json::Value data = BuildTicketCommentJson(view, viewer, can_delete_any);
        result->setData(data);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

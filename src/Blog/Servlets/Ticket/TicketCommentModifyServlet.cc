#include "TicketCommentModifyServlet.hpp"

#include "../../Service/TicketCollaborationService.hpp"
#include "TicketServletHelper.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

TicketCommentModifyServlet::TicketCommentModifyServlet()
    : BlogLoginedServlet("TicketCommentModifyServlet")
{
}

int32_t TicketCommentModifyServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        std::string type = request->getParam("ticket_type");
        int64_t ticket_id = request->getParamAs<int64_t>("ticket_id", 0);
        int64_t comment_id = request->getParamAs<int64_t>("comment_id", 0);
        if (type.empty() || ticket_id <= 0 || comment_id <= 0) {
            result->setErrno(PARAM_MISSING);
            break;
        }
        Viewer viewer = getViewer(request);
        if (!viewer.valid()) {
            result->setErrno(NOT_LOGIN);
            break;
        }

        auto method = request->getMethod();
        if (method == chen::http::HttpMethod::PATCH) {
            Json::Value body;
            if (!chen::JsonUtil::FromString(body, request->getBody()) || !body.isObject()
                || !body["content"].isString()) {
                result->setErrno(PARAM_INVALID);
                break;
            }
            TicketCommentUpdateInput input;
            input.content = body["content"].asString();
            if (body.isMember("mentioned_user_ids")) {
                if (!body["mentioned_user_ids"].isArray()) {
                    result->setErrno(PARAM_INVALID);
                    break;
                }
                input.has_mentioned_user_ids = true;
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
            auto rt = TicketCollaborationService::UpdateComment(viewer, type, ticket_id, comment_id, input, view);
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
            break;
        }

        if (method == chen::http::HttpMethod::DELETE) {
            auto rt = TicketCollaborationService::DeleteComment(viewer, type, ticket_id, comment_id);
            if (rt != TicketCollaborationService::Result::Ok) {
                SetTicketCollaborationError(result, rt, type);
                break;
            }
            Json::Value data(Json::objectValue);
            data["deleted"] = 1;
            result->setData(data);
            break;
        }

        result->setErrno(METHOD_NOT_ALLOWED);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

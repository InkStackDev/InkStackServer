#include "TicketServletHelper.hpp"

#include "../../../Common/ErrorCodes.hpp"
#include "../../Domain/OrganizationTypes.hpp"
#include "../../Repository/OrganizationUserRelRepository.hpp"
#include "../../Service/UserQueryService.hpp"
#include "../../Util/Util.hpp"

#include <Chen/DB/DB.hpp>
#include <Chen/Util/JsonUtil.hpp>

static std::string TicketServletExcerpt(const std::string& content)
{
    const size_t max_chars = 80;
    size_t chars = 0;
    size_t pos = 0;
    while (pos < content.size() && chars < max_chars) {
        unsigned char ch = static_cast<unsigned char>(content[pos]);
        size_t step = 1;
        if ((ch & 0xE0) == 0xC0) {
            step = 2;
        } else if ((ch & 0xF0) == 0xE0) {
            step = 3;
        } else if ((ch & 0xF8) == 0xF0) {
            step = 4;
        }
        if (pos + step > content.size()) {
            step = content.size() - pos;
        }
        pos += step;
        ++chars;
    }
    if (pos < content.size()) {
        return content.substr(0, pos) + "…";
    }
    return content;
}

static Json::Value TicketServletAuthor(int64_t user_id, int64_t org_id, bool with_role)
{
    Json::Value author(Json::objectValue);
    author["id"] = static_cast<Json::Int64>(user_id);
    UserQueryService::Brief brief;
    UserQueryService::GetUserBrief(user_id, brief);
    author["name"] = brief.name;
    author["avatar"] = brief.avatar;
    if (with_role) {
        int32_t role = 0;
        auto db = GetDB();
        if (db) {
            auto rel = OrganizationUserRelRepository::GetByOrgAndUser(org_id, user_id, db);
            if (rel && !rel->getIsDeleted()) {
                role = rel->getRole();
            }
        }
        const char* role_name = "member";
        if (role == OrgRole::REPORTER) {
            role_name = "reporter";
        } else if (role == OrgRole::DEVELOPER) {
            role_name = "developer";
        } else if (role == OrgRole::DEV_LEAD) {
            role_name = "dev_lead";
        } else if (role == OrgRole::ORG_ADMIN) {
            role_name = "org_admin";
        }
        author["role"] = role_name;
    }
    return author;
}

void SetTicketCollaborationError(Result::ptr result, TicketCollaborationService::Result code, const std::string& type)
{
    switch (code) {
    case TicketCollaborationService::Result::Ok:
        return;
    case TicketCollaborationService::Result::InvalidType:
        result->setErrno(RD_INVALID_TYPE);
        return;
    case TicketCollaborationService::Result::TicketNotFound:
        if (type == "bug") {
            result->setErrno(BUG_NOT_FOUND);
        } else if (type == "task") {
            result->setErrno(TASK_NOT_FOUND);
        } else {
            result->setErrno(REQUIREMENT_NOT_FOUND);
        }
        return;
    case TicketCollaborationService::Result::AccessDenied:
        result->setErrno(ACCESS_DENIED);
        return;
    case TicketCollaborationService::Result::InvalidContent:
        result->setErrno(TICKET_COMMENT_CONTENT_INVALID);
        return;
    case TicketCollaborationService::Result::InvalidReply:
        result->setErrno(TICKET_COMMENT_REPLY_INVALID);
        return;
    case TicketCollaborationService::Result::InvalidMention:
        result->setErrno(TICKET_COMMENT_MENTION_INVALID);
        return;
    case TicketCollaborationService::Result::CommentNotFound:
        result->setErrno(TICKET_COMMENT_NOT_FOUND);
        return;
    case TicketCollaborationService::Result::CommentForbidden:
        result->setErrno(TICKET_COMMENT_FORBIDDEN);
        return;
    case TicketCollaborationService::Result::TooFrequent:
        result->setErrno(TICKET_COMMENT_TOO_FREQUENT);
        return;
    case TicketCollaborationService::Result::RedisError:
        result->setErrno(REDIS_OPERATION_FAILED);
        return;
    case TicketCollaborationService::Result::DbError:
        result->setErrno(DB_OPERATION_FAILED);
        return;
    }
}

Json::Value BuildTicketCommentJson(const TicketCommentView& view, const Viewer& viewer, bool can_delete_any)
{
    Json::Value item(Json::objectValue);
    if (!view.comment) {
        return item;
    }
    const auto& comment = view.comment;
    int64_t author_id = comment->getAuthorId();
    item["id"] = static_cast<Json::Int64>(comment->getId());
    item["ticket_type"] = comment->getTicketType();
    item["ticket_id"] = static_cast<Json::Int64>(comment->getTicketId());
    item["org_id"] = static_cast<Json::Int64>(comment->getOrgId());
    item["content"] = comment->getContent();
    item["author"] = TicketServletAuthor(author_id, comment->getOrgId(), true);

    if (view.reply_to) {
        Json::Value reply(Json::objectValue);
        reply["id"] = static_cast<Json::Int64>(view.reply_to->getId());
        reply["author"] = TicketServletAuthor(view.reply_to->getAuthorId(), comment->getOrgId(), false);
        reply["content_excerpt"] = TicketServletExcerpt(view.reply_to->getContent());
        item["reply_to"] = reply;
    } else {
        item["reply_to"] = Json::nullValue;
    }

    Json::Value mentions(Json::arrayValue);
    for (int64_t user_id : view.mentioned_user_ids) {
        Json::Value mention(Json::objectValue);
        mention["user_id"] = static_cast<Json::Int64>(user_id);
        UserQueryService::Brief brief;
        UserQueryService::GetUserBrief(user_id, brief);
        mention["name"] = brief.name;
        mentions.append(mention);
    }
    item["mentions"] = mentions;
    item["created_at"] = static_cast<Json::Int64>(comment->getCreateTime());
    item["updated_at"] = static_cast<Json::Int64>(comment->getUpdateTime());
    item["can_edit"] = author_id == viewer.user_id;
    item["can_delete"] = author_id == viewer.user_id || can_delete_any;
    return item;
}

Json::Value BuildTicketActivityJson(const DB::TicketActivityInfo::ptr& info)
{
    Json::Value item(Json::objectValue);
    if (!info) {
        return item;
    }
    item["id"] = static_cast<Json::Int64>(info->getId());
    item["ticket_type"] = info->getTicketType();
    item["ticket_id"] = static_cast<Json::Int64>(info->getTicketId());
    item["org_id"] = static_cast<Json::Int64>(info->getOrgId());
    item["action"] = info->getAction();
    item["field"] = info->getField();
    if (info->getFromValue().empty()) {
        item["from_value"] = Json::nullValue;
    } else {
        item["from_value"] = info->getFromValue();
    }
    if (info->getToValue().empty()) {
        item["to_value"] = Json::nullValue;
    } else {
        item["to_value"] = info->getToValue();
    }
    Json::Value meta(Json::objectValue);
    if (!info->getMeta().empty()) {
        Json::Value parsed;
        if (chen::JsonUtil::FromString(parsed, info->getMeta()) && parsed.isObject()) {
            meta = parsed;
        }
    }
    item["meta"] = meta;
    item["actor"] = TicketServletAuthor(info->getActorId(), info->getOrgId(), false);
    item["created_at"] = static_cast<Json::Int64>(info->getCreateTime());
    return item;
}

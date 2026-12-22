#include "TicketCollaborationService.hpp"

#include <cctype>
#include <map>
#include <set>
#include <utility>

#include <json/json.h>

#include <Chen/DB/DB.hpp>
#include <Chen/DB/QueryBuilder.hpp>
#include <Chen/DB/Redis.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/JsonUtil.hpp>
#include <Chen/Util/RandomUtil.hpp>
#include <Chen/Util/TimeUtil.hpp>

#include "../Access/AccessPolicy.hpp"
#include "../Access/AccessScopeResolver.hpp"
#include "../Config/AppConfig.hpp"
#include "../Domain/OrganizationTypes.hpp"
#include "../Domain/RdTypes.hpp"
#include "../Message/MessagePush.hpp"
#include "../Repository/BugRepository.hpp"
#include "../Repository/OrganizationUserRelRepository.hpp"
#include "../Repository/RequirementRepository.hpp"
#include "../Repository/TaskRepository.hpp"
#include "../Util/Util.hpp"
#include "NotificationService.hpp"
#include "UserQueryService.hpp"

#include "DB/TicketCommentMentionInfo.hpp"
#include "DB/TicketWatcherInfo.hpp"

static const int32_t kTicketCommentMaxLength = 5000;
static const int32_t kTicketCommentExcerptLength = 80;
static const int64_t kTicketCommentRateWindowMs = 10 * 1000;
static const int64_t kTicketCommentRateLimit = 5;

static std::string TicketTrim(const std::string& value)
{
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(begin, end - begin);
}

static size_t TicketUtf8Length(const std::string& value)
{
    size_t count = 0;
    for (unsigned char ch : value) {
        if ((ch & 0xC0) != 0x80) {
            ++count;
        }
    }
    return count;
}

static std::string TicketTruncateUtf8(const std::string& value, size_t max_chars)
{
    size_t chars = 0;
    size_t pos = 0;
    while (pos < value.size() && chars < max_chars) {
        unsigned char ch = static_cast<unsigned char>(value[pos]);
        size_t step = 1;
        if ((ch & 0xE0) == 0xC0) {
            step = 2;
        } else if ((ch & 0xF0) == 0xE0) {
            step = 3;
        } else if ((ch & 0xF8) == 0xF0) {
            step = 4;
        }
        if (pos + step > value.size()) {
            step = value.size() - pos;
        }
        pos += step;
        ++chars;
    }
    if (pos < value.size()) {
        return value.substr(0, pos) + "…";
    }
    return value;
}

static bool TicketIsActiveMember(int64_t org_id, int64_t user_id, chen::IDB::ptr conn)
{
    if (org_id <= 0 || user_id <= 0 || !conn) {
        return false;
    }
    auto rel = OrganizationUserRelRepository::GetByOrgAndUser(org_id, user_id, conn);
    if (!rel) {
        return false;
    }
    return !rel->getIsDeleted() && rel->getStatus() == OrgMemberStatus::APPROVED;
}

static std::string TicketUserName(int64_t user_id)
{
    if (user_id <= 0) {
        return "未指派";
    }
    UserQueryService::Brief brief;
    if (UserQueryService::GetUserBrief(user_id, brief) && !brief.name.empty()) {
        return brief.name;
    }
    return "用户 #" + std::to_string(user_id);
}

static std::string TicketStatusLabel(const std::string& type, int32_t status)
{
    if (type == "requirement") {
        switch (status) {
        case RequirementStatus::DRAFT:
            return "新建";
        case RequirementStatus::PENDING:
            return "开发中";
        case RequirementStatus::IN_PROGRESS:
            return "测试中";
        case RequirementStatus::DONE:
            return "已完成";
        case RequirementStatus::CLOSED:
            return "已关闭";
        default:
            return "未知";
        }
    }
    if (type == "bug") {
        switch (status) {
        case BugStatus::PENDING:
            return "待处理";
        case BugStatus::IN_PROGRESS:
            return "处理中";
        case BugStatus::FIXED:
            return "已验证";
        case BugStatus::CLOSED:
            return "已关闭";
        case BugStatus::REOPENED:
            return "重新打开";
        default:
            return "未知";
        }
    }
    switch (status) {
    case TaskStatus::TODO:
        return "待办";
    case TaskStatus::IN_PROGRESS:
        return "进行中";
    case TaskStatus::DONE:
        return "已完成";
    case TaskStatus::CLOSED:
        return "已关闭";
    default:
        return "未知";
    }
}

static std::string TicketPriorityLabel(int32_t priority)
{
    switch (priority) {
    case 1:
        return "低";
    case 2:
        return "中";
    case 3:
        return "高";
    case 4:
        return "紧急";
    default:
        return "未知";
    }
}

static std::string TicketSeverityLabel(int32_t severity)
{
    switch (severity) {
    case 1:
        return "轻微";
    case 2:
        return "一般";
    case 3:
        return "严重";
    case 4:
        return "致命";
    default:
        return "未知";
    }
}

static std::string TicketDeadlineLabel(int64_t deadline)
{
    if (deadline <= 0) {
        return "";
    }
    return chen::TimeUtil::Time2StrSec(deadline, "%Y-%m-%d %H:%M:%S");
}

static std::string TicketRelatedLabel(const std::string& type, int64_t id)
{
    if (id <= 0) {
        return "";
    }
    if (type == "requirement") {
        return "需求 #" + std::to_string(id);
    }
    if (type == "bug") {
        return "缺陷 #" + std::to_string(id);
    }
    return "任务 #" + std::to_string(id);
}

static std::string TicketMetaRange(const std::string& from_key, const std::string& to_key, int64_t from, int64_t to)
{
    Json::Value meta(Json::objectValue);
    meta[from_key] = static_cast<Json::Int64>(from);
    meta[to_key] = static_cast<Json::Int64>(to);
    return chen::JsonUtil::ToString(meta);
}

static bool TicketAppendActivity(
    chen::IDB::ptr conn,
    const std::string& type,
    int64_t ticket_id,
    int64_t org_id,
    int64_t actor_id,
    const std::string& action,
    const std::string& field,
    const std::string& from_value,
    const std::string& to_value,
    const std::string& meta)
{
    if (!conn) {
        return false;
    }
    auto info = std::make_shared<DB::TicketActivityInfo>();
    info->setTicketType(type);
    info->setTicketId(ticket_id);
    info->setOrgId(org_id);
    info->setActorId(actor_id);
    info->setAction(action);
    info->setField(field);
    info->setFromValue(from_value);
    info->setToValue(to_value);
    info->setMeta(meta);
    info->setCreateTime(chen::TimeUtil::GetCurrentSec());
    return DB::TicketActivityInfoDao::Insert(info, conn) == 0;
}

static bool TicketEnsureWatcher(
    const std::string& type,
    int64_t ticket_id,
    int64_t org_id,
    int64_t user_id,
    bool reactivate,
    chen::IDB::ptr conn)
{
    if (!conn || user_id <= 0) {
        return true;
    }
    auto qb = DB::TicketWatcherInfoDao::newQuery();
    if (!qb) {
        return false;
    }
    qb->where("ticket_type", "=", type);
    qb->where("ticket_id", "=", ticket_id);
    qb->where("user_id", "=", user_id);
    std::vector<DB::TicketWatcherInfo::ptr> rows;
    if (DB::TicketWatcherInfoDao::QueryByBuilder(rows, qb, conn) != 0) {
        return false;
    }
    if (!rows.empty()) {
        if (!reactivate) {
            return true;
        }
        for (const auto& row : rows) {
            if (row->getIsDeleted() == 0) {
                return true;
            }
        }
        auto revive = rows.front();
        revive->setIsDeleted(0);
        return DB::TicketWatcherInfoDao::Update(revive, conn) == 0;
    }
    auto info = std::make_shared<DB::TicketWatcherInfo>();
    info->setTicketType(type);
    info->setTicketId(ticket_id);
    info->setOrgId(org_id);
    info->setUserId(user_id);
    info->setIsDeleted(0);
    info->setCreateTime(chen::TimeUtil::GetCurrentSec());
    return DB::TicketWatcherInfoDao::Insert(info, conn) == 0;
}

static std::vector<int64_t> TicketListWatchers(const std::string& type, int64_t ticket_id, chen::IDB::ptr conn)
{
    std::vector<int64_t> result;
    if (!conn) {
        return result;
    }
    auto qb = DB::TicketWatcherInfoDao::newQuery();
    if (!qb) {
        return result;
    }
    qb->where("ticket_type", "=", type);
    qb->where("ticket_id", "=", ticket_id);
    qb->where("is_deleted", "=", static_cast<int64_t>(0));
    qb->orderBy("id", "ASC");
    std::vector<DB::TicketWatcherInfo::ptr> rows;
    if (DB::TicketWatcherInfoDao::QueryByBuilder(rows, qb, conn) != 0) {
        return result;
    }
    for (const auto& row : rows) {
        result.push_back(row->getUserId());
    }
    return result;
}

static void TicketSendNotification(
    int64_t user_id,
    int64_t sender_id,
    const std::string& type,
    const std::string& title_id,
    const std::string& content_id,
    const std::string& ticket_type,
    int64_t ticket_id,
    int64_t org_id,
    int64_t comment_id,
    std::map<std::string, std::string> params)
{
    if (user_id <= 0) {
        return;
    }
    params["ticket_type"] = ticket_type;
    params["ticket_id"] = std::to_string(ticket_id);
    params["org_id"] = std::to_string(org_id);
    params["link"] = TicketCollaborationService::TicketPath(ticket_type, ticket_id, comment_id);
    if (comment_id > 0) {
        params["comment_id"] = std::to_string(comment_id);
    }

    NotificationData data{};
    data.user_id = user_id;
    data.title_id = title_id;
    data.content_id = content_id;
    data.article_id = ticket_id;
    data.params = params;
    data.type = type;
    data.sender_id = sender_id;
    data.comment_id = comment_id;

    auto notif = NotificationService::AddNotification(data);
    if (!notif) {
        WARN(LOG_ROOT()) << "send ticket notification failed, user=" << user_id << " type=" << type;
        return;
    }

    Json::Value ws;
    ws["id"] = static_cast<Json::Int64>(notif->getId());
    ws["title"] = notif->getTitle();
    ws["content"] = notif->getContent();
    ws["title_id"] = notif->getTitleId();
    ws["content_id"] = notif->getContentId();
    Json::Value params_json(Json::objectValue);
    for (const auto& item : params) {
        params_json[item.first] = item.second;
    }
    ws["params"] = params_json;
    ws["type"] = type;
    ws["sender_id"] = static_cast<Json::Int64>(sender_id);
    UserQueryService::Brief sender;
    UserQueryService::GetUserBrief(sender_id, sender);
    ws["sender_name"] = sender.name;
    ws["sender_avatar"] = sender.avatar;
    ws["is_read"] = false;
    ws["create_time"] = static_cast<Json::Int64>(notif->getCreateTime());
    ws["ticket_type"] = ticket_type;
    ws["ticket_id"] = static_cast<Json::Int64>(ticket_id);
    ws["org_id"] = static_cast<Json::Int64>(org_id);
    ws["link"] = params["link"];
    if (comment_id > 0) {
        ws["comment_id"] = static_cast<Json::Int64>(comment_id);
    }
    SendNotificationToUser(user_id, chen::JsonUtil::ToString(ws));
}

static TicketCollaborationService::Result TicketCheckCommentRateLimit(
    const std::string& type,
    int64_t ticket_id,
    int64_t user_id)
{
    static const char* script = "local key = KEYS[1] "
                                "local now = tonumber(ARGV[1]) "
                                "local window = tonumber(ARGV[2]) "
                                "local limit = tonumber(ARGV[3]) "
                                "redis.call('ZREMRANGEBYSCORE', key, 0, now - window) "
                                "if redis.call('ZCARD', key) >= limit then return 0 end "
                                "redis.call('ZADD', key, now, ARGV[4]) "
                                "redis.call('PEXPIRE', key, window) "
                                "return 1";
    int64_t now_ms = static_cast<int64_t>(chen::TimeUtil::GetCurrentMs());
    std::string key = "ticket:comment:rate:" + type + ":" + std::to_string(ticket_id) + ":" + std::to_string(user_id);
    std::vector<std::string> args;
    args.push_back("eval");
    args.push_back(script);
    args.push_back("1");
    args.push_back(key);
    args.push_back(std::to_string(now_ms));
    args.push_back(std::to_string(kTicketCommentRateWindowMs));
    args.push_back(std::to_string(kTicketCommentRateLimit));
    args.push_back(std::to_string(now_ms) + ":" + chen::RandomUtil::RandString(12));
    auto reply = chen::RedisUtil::Cmd(GetRedisPoolName(), args);
    if (!reply || reply->type != REDIS_REPLY_INTEGER) {
        WARN(LOG_ROOT()) << "ticket comment rate limit unavailable, type=" << type << " ticket_id=" << ticket_id
                         << " user_id=" << user_id;
        return TicketCollaborationService::Result::RedisError;
    }
    if (reply->integer <= 0) {
        return TicketCollaborationService::Result::TooFrequent;
    }
    return TicketCollaborationService::Result::Ok;
}

struct TicketWatcherBackfillRow {
    int64_t id = 0;
    int64_t org_id = 0;
    int64_t creator_id = 0;
    int64_t assignee_id = 0;
};

static bool TicketBackfillWatchersForTable(
    const std::string& type,
    const std::string& table,
    chen::IDB::ptr conn,
    int64_t& inserted)
{
    const int32_t kBatchSize = 200;
    int64_t last_id = 0;
    while (true) {
        auto qb = chen::QueryBuilder::Create(table);
        if (!qb) {
            return false;
        }
        qb->select("id, org_id, creator_id, assignee_id");
        qb->where("is_deleted", "=", static_cast<int64_t>(0));
        qb->where("id", ">", last_id);
        qb->orderBy("id", "ASC");
        qb->limit(kBatchSize);
        auto data = qb->executeQuery(conn);
        if (!data) {
            ERROR(LOG_ROOT()) << "ticket watcher backfill query failed, type=" << type;
            return false;
        }
        std::vector<TicketWatcherBackfillRow> rows;
        while (data->next()) {
            TicketWatcherBackfillRow row;
            row.id = data->getInt64(0);
            row.org_id = data->getInt64(1);
            row.creator_id = data->getInt64(2);
            row.assignee_id = data->getInt64(3);
            last_id = row.id;
            rows.push_back(row);
        }
        if (rows.empty()) {
            break;
        }

        std::vector<int64_t> ticket_ids;
        ticket_ids.reserve(rows.size());
        for (const auto& row : rows) {
            ticket_ids.push_back(row.id);
        }
        auto watcher_qb = DB::TicketWatcherInfoDao::newQuery();
        if (!watcher_qb) {
            return false;
        }
        watcher_qb->where("ticket_type", "=", type);
        watcher_qb->whereIn("ticket_id", ticket_ids);
        std::vector<DB::TicketWatcherInfo::ptr> existing;
        if (DB::TicketWatcherInfoDao::QueryByBuilder(existing, watcher_qb, conn) != 0) {
            ERROR(LOG_ROOT()) << "ticket watcher backfill load failed, type=" << type;
            return false;
        }
        std::set<std::pair<int64_t, int64_t>> known;
        for (const auto& watcher : existing) {
            // 包含已取关（is_deleted=1）的记录，避免把用户主动取关的关系重新恢复。
            known.insert(std::make_pair(watcher->getTicketId(), watcher->getUserId()));
        }
        for (const auto& row : rows) {
            int64_t candidates[2] = {row.creator_id, row.assignee_id};
            for (int64_t user_id : candidates) {
                if (user_id <= 0) {
                    continue;
                }
                auto key = std::make_pair(row.id, user_id);
                if (known.count(key)) {
                    continue;
                }
                if (!TicketEnsureWatcher(type, row.id, row.org_id, user_id, false, conn)) {
                    ERROR(LOG_ROOT()) << "ticket watcher backfill insert failed, type=" << type
                                      << " ticket_id=" << row.id << " user_id=" << user_id;
                    return false;
                }
                known.insert(key);
                ++inserted;
            }
        }
    }
    return true;
}

static bool TicketValidateMentions(
    int64_t org_id,
    std::vector<int64_t> input,
    std::vector<int64_t>& out,
    chen::IDB::ptr conn)
{
    out.clear();
    if (!conn) {
        return false;
    }
    std::set<int64_t> seen;
    for (int64_t user_id : input) {
        if (user_id <= 0) {
            return false;
        }
        if (seen.count(user_id)) {
            continue;
        }
        if (!TicketIsActiveMember(org_id, user_id, conn)) {
            return false;
        }
        seen.insert(user_id);
        out.push_back(user_id);
    }
    return true;
}

static bool TicketLoadMentions(int64_t comment_id, std::vector<int64_t>& out, chen::IDB::ptr conn)
{
    out.clear();
    auto qb = DB::TicketCommentMentionInfoDao::newQuery();
    if (!qb) {
        return false;
    }
    qb->where("comment_id", "=", comment_id);
    qb->orderBy("id", "ASC");
    std::vector<DB::TicketCommentMentionInfo::ptr> rows;
    if (DB::TicketCommentMentionInfoDao::QueryByBuilder(rows, qb, conn) != 0) {
        return false;
    }
    for (const auto& row : rows) {
        out.push_back(row->getUserId());
    }
    return true;
}

static bool TicketInsertMentions(
    chen::IDB::ptr conn,
    int64_t comment_id,
    const std::string& type,
    int64_t ticket_id,
    int64_t org_id,
    const std::vector<int64_t>& user_ids)
{
    for (int64_t user_id : user_ids) {
        auto info = std::make_shared<DB::TicketCommentMentionInfo>();
        info->setCommentId(comment_id);
        info->setTicketType(type);
        info->setTicketId(ticket_id);
        info->setOrgId(org_id);
        info->setUserId(user_id);
        info->setCreateTime(chen::TimeUtil::GetCurrentSec());
        if (DB::TicketCommentMentionInfoDao::Insert(info, conn) != 0) {
            return false;
        }
    }
    return true;
}

static bool TicketBuildCommentView(
    const DB::TicketCommentInfo::ptr& comment,
    TicketCommentView& out,
    chen::IDB::ptr conn)
{
    if (!comment) {
        return false;
    }
    out = TicketCommentView{};
    out.comment = comment;
    if (comment->getReplyToId() > 0) {
        auto reply = DB::TicketCommentInfoDao::Query(comment->getReplyToId(), conn);
        if (reply && !reply->getIsDeleted() && reply->getTicketType() == comment->getTicketType()
            && reply->getTicketId() == comment->getTicketId()) {
            out.reply_to = reply;
        }
    }
    return TicketLoadMentions(comment->getId(), out.mentioned_user_ids, conn);
}

static bool TicketFillStats(
    const std::string& type,
    int64_t ticket_id,
    int64_t user_id,
    TicketCollaborationStats& out,
    chen::IDB::ptr conn)
{
    out = TicketCollaborationStats{};
    if (!conn) {
        return false;
    }
    auto qb = DB::TicketWatcherInfoDao::newQuery();
    if (!qb) {
        return false;
    }
    qb->where("ticket_type", "=", type);
    qb->where("ticket_id", "=", ticket_id);
    qb->where("is_deleted", "=", static_cast<int64_t>(0));
    int64_t watcher_count = 0;
    if (qb->executeCount(watcher_count, conn) != 0) {
        return false;
    }
    out.watcher_count = watcher_count;
    out.is_watching = false;
    if (user_id > 0) {
        auto self_qb = DB::TicketWatcherInfoDao::newQuery();
        if (!self_qb) {
            return false;
        }
        self_qb->where("ticket_type", "=", type);
        self_qb->where("ticket_id", "=", ticket_id);
        self_qb->where("user_id", "=", user_id);
        self_qb->where("is_deleted", "=", static_cast<int64_t>(0));
        std::vector<DB::TicketWatcherInfo::ptr> rows;
        if (DB::TicketWatcherInfoDao::QueryByBuilder(rows, self_qb, conn) != 0) {
            return false;
        }
        out.is_watching = !rows.empty();
    }
    auto comment_qb = DB::TicketCommentInfoDao::newQuery();
    if (!comment_qb) {
        return false;
    }
    comment_qb->where("ticket_type", "=", type);
    comment_qb->where("ticket_id", "=", ticket_id);
    comment_qb->where("is_deleted", "=", static_cast<int64_t>(0));
    int64_t comment_count = 0;
    if (comment_qb->executeCount(comment_count, conn) != 0) {
        return false;
    }
    out.comment_count = comment_count;
    return true;
}

static void TicketRecordCreated(const TicketSnapshot& after, const Viewer& viewer, chen::IDB::ptr db)
{
    Json::Value meta(Json::objectValue);
    meta["title"] = after.title;
    TicketAppendActivity(
        db, after.type, after.id, after.org_id, viewer.user_id, "created", "", "", "", chen::JsonUtil::ToString(meta));
}

static void TicketRecordChanges(
    const TicketSnapshot& before,
    const TicketSnapshot& after,
    const Viewer& viewer,
    chen::IDB::ptr db)
{
    if (before.status != after.status) {
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "status_changed", "status",
            TicketStatusLabel(after.type, before.status), TicketStatusLabel(after.type, after.status),
            TicketMetaRange("from_status", "to_status", before.status, after.status));
    }
    if (before.assignee_id != after.assignee_id) {
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "assignee_changed", "assignee_id",
            TicketUserName(before.assignee_id), TicketUserName(after.assignee_id),
            TicketMetaRange("from_assignee_id", "to_assignee_id", before.assignee_id, after.assignee_id));
    }
    if (before.priority != after.priority) {
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "priority_changed", "priority",
            TicketPriorityLabel(before.priority), TicketPriorityLabel(after.priority),
            TicketMetaRange("from_priority", "to_priority", before.priority, after.priority));
    }
    if (before.severity != after.severity) {
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "severity_changed", "severity",
            TicketSeverityLabel(before.severity), TicketSeverityLabel(after.severity),
            TicketMetaRange("from_severity", "to_severity", before.severity, after.severity));
    }
    if (before.deadline != after.deadline) {
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "deadline_changed", "deadline",
            TicketDeadlineLabel(before.deadline), TicketDeadlineLabel(after.deadline),
            TicketMetaRange("from_deadline", "to_deadline", before.deadline, after.deadline));
    }
    if (before.title != after.title) {
        Json::Value meta(Json::objectValue);
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "title_changed", "title", before.title, after.title,
            chen::JsonUtil::ToString(meta));
    }
    if (before.description != after.description) {
        Json::Value meta(Json::objectValue);
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "description_changed", "description", "", "",
            chen::JsonUtil::ToString(meta));
    }
    if (before.iteration != after.iteration) {
        Json::Value meta(Json::objectValue);
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "iteration_changed", "iteration", before.iteration,
            after.iteration, chen::JsonUtil::ToString(meta));
    }
    if (before.category != after.category) {
        Json::Value meta(Json::objectValue);
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "category_changed", "category", before.category,
            after.category, chen::JsonUtil::ToString(meta));
    }
    if (before.requirement_id != after.requirement_id) {
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "related_changed", "requirement_id",
            TicketRelatedLabel("requirement", before.requirement_id),
            TicketRelatedLabel("requirement", after.requirement_id),
            TicketMetaRange("from_requirement_id", "to_requirement_id", before.requirement_id, after.requirement_id));
    }
    if (before.bug_id != after.bug_id) {
        TicketAppendActivity(
            db, after.type, after.id, after.org_id, viewer.user_id, "related_changed", "bug_id",
            TicketRelatedLabel("bug", before.bug_id), TicketRelatedLabel("bug", after.bug_id),
            TicketMetaRange("from_bug_id", "to_bug_id", before.bug_id, after.bug_id));
    }
}

static void TicketNotifyAssignee(const TicketSnapshot& after, const Viewer& viewer, chen::IDB::ptr db)
{
    if (after.assignee_id <= 0 || after.assignee_id == viewer.user_id) {
        return;
    }
    std::string type;
    std::string title_id;
    std::string content_id;
    if (after.type == "requirement") {
        type = "requirement_assigned";
        title_id = "notification.rd_assign.requirement.title";
        content_id = "notification.rd_assign.requirement.content";
    } else if (after.type == "bug") {
        type = "bug_assigned";
        title_id = "notification.rd_assign.bug.title";
        content_id = "notification.rd_assign.bug.content";
    } else if (after.type == "task") {
        type = "task_assigned";
        title_id = "notification.rd_assign.task.title";
        content_id = "notification.rd_assign.task.content";
    } else {
        return;
    }
    std::map<std::string, std::string> params;
    params["title"] = after.title;
    TicketSendNotification(
        after.assignee_id, viewer.user_id, type, title_id, content_id, after.type, after.id, after.org_id, 0, params);
}

static void TicketNotifyStatusChanged(
    const TicketSnapshot& before,
    const TicketSnapshot& after,
    const Viewer& viewer,
    chen::IDB::ptr db,
    std::set<int64_t>& notified)
{
    if (before.status == after.status) {
        return;
    }
    std::vector<int64_t> watchers = TicketListWatchers(after.type, after.id, db);
    for (int64_t user_id : watchers) {
        if (user_id <= 0 || user_id == viewer.user_id || notified.count(user_id)) {
            continue;
        }
        if (!TicketIsActiveMember(after.org_id, user_id, db)) {
            continue;
        }
        std::map<std::string, std::string> params;
        params["title"] = after.title;
        params["actor_name"] = TicketUserName(viewer.user_id);
        params["from"] = TicketStatusLabel(after.type, before.status);
        params["to"] = TicketStatusLabel(after.type, after.status);
        TicketSendNotification(
            user_id, viewer.user_id, "ticket_status_changed", "notification.ticket_status_changed.title",
            "notification.ticket_status_changed.content", after.type, after.id, after.org_id, 0, params);
        notified.insert(user_id);
    }
}

bool TicketCollaborationService::IsValidTicketType(const std::string& type)
{
    return type == "requirement" || type == "bug" || type == "task";
}

TicketCollaborationService::Result TicketCollaborationService::ResolveTarget(
    const Viewer& viewer,
    const std::string& type,
    int64_t ticket_id,
    TicketTarget& out)
{
    out = TicketTarget{};
    if (!IsValidTicketType(type)) {
        return Result::InvalidType;
    }
    if (!viewer.valid()) {
        return Result::AccessDenied;
    }
    if (ticket_id <= 0) {
        return Result::TicketNotFound;
    }
    auto db = GetDB();
    if (!db) {
        return Result::DbError;
    }
    int64_t org_id = 0;
    int64_t creator_id = 0;
    int64_t assignee_id = 0;
    std::string title;
    if (type == "requirement") {
        auto info = RequirementRepository::Get(ticket_id, db);
        if (!info || info->getIsDeleted()) {
            return Result::TicketNotFound;
        }
        org_id = info->getOrgId();
        creator_id = info->getCreatorId();
        assignee_id = info->getAssigneeId();
        title = info->getTitle();
    } else if (type == "bug") {
        auto info = BugRepository::Get(ticket_id, db);
        if (!info || info->getIsDeleted()) {
            return Result::TicketNotFound;
        }
        org_id = info->getOrgId();
        creator_id = info->getCreatorId();
        assignee_id = info->getAssigneeId();
        title = info->getTitle();
    } else {
        auto info = TaskRepository::Get(ticket_id, db);
        if (!info || info->getIsDeleted()) {
            return Result::TicketNotFound;
        }
        org_id = info->getOrgId();
        creator_id = info->getCreatorId();
        assignee_id = info->getAssigneeId();
        title = info->getTitle();
    }

    OrgScope scope;
    if (!AccessScopeResolver::ResolveOrgs(scope, viewer, db)) {
        return Result::DbError;
    }
    bool allowed = false;
    if (type == "requirement") {
        allowed = AccessPolicy::CanViewRequirement(viewer, scope, org_id);
    } else if (type == "bug") {
        allowed = AccessPolicy::CanViewBug(viewer, scope, org_id);
    } else {
        allowed = AccessPolicy::CanViewTask(viewer, scope, org_id, creator_id, assignee_id);
    }
    if (!allowed) {
        return Result::AccessDenied;
    }
    out.type = type;
    out.id = ticket_id;
    out.org_id = org_id;
    out.creator_id = creator_id;
    out.assignee_id = assignee_id;
    out.title = title;
    return Result::Ok;
}

TicketCollaborationService::Result TicketCollaborationService::ListComments(
    const Viewer& viewer,
    const std::string& type,
    int64_t ticket_id,
    int32_t offset,
    int32_t limit,
    std::vector<TicketCommentView>& out,
    int64_t& total)
{
    out.clear();
    total = 0;
    TicketTarget target;
    Result target_result = ResolveTarget(viewer, type, ticket_id, target);
    if (target_result != Result::Ok) {
        return target_result;
    }
    auto db = GetDB();
    if (!db) {
        return Result::DbError;
    }
    auto qb = DB::TicketCommentInfoDao::newQuery();
    if (!qb) {
        return Result::DbError;
    }
    qb->where("ticket_type", "=", type);
    qb->where("ticket_id", "=", ticket_id);
    qb->where("is_deleted", "=", static_cast<int64_t>(0));
    qb->orderBy("create_time", "ASC");
    qb->orderBy("id", "ASC");
    std::vector<DB::TicketCommentInfo::ptr> rows;
    if (DB::TicketCommentInfoDao::QueryByBuilderPages(rows, total, qb, offset, limit, db) != 0) {
        return Result::DbError;
    }
    for (const auto& row : rows) {
        TicketCommentView view;
        if (!TicketBuildCommentView(row, view, db)) {
            return Result::DbError;
        }
        out.push_back(view);
    }
    return Result::Ok;
}

TicketCollaborationService::Result TicketCollaborationService::CreateComment(
    const Viewer& viewer,
    const std::string& type,
    int64_t ticket_id,
    const TicketCommentInput& input,
    TicketCommentView& out)
{
    out = TicketCommentView{};
    TicketTarget target;
    Result target_result = ResolveTarget(viewer, type, ticket_id, target);
    if (target_result != Result::Ok) {
        return target_result;
    }
    std::string content = TicketTrim(input.content);
    if (content.empty() || TicketUtf8Length(content) > static_cast<size_t>(kTicketCommentMaxLength)) {
        return Result::InvalidContent;
    }
    auto db = GetDB();
    if (!db) {
        return Result::DbError;
    }
    DB::TicketCommentInfo::ptr reply;
    if (input.reply_to_id > 0) {
        reply = DB::TicketCommentInfoDao::Query(input.reply_to_id, db);
        if (!reply || reply->getIsDeleted() || reply->getTicketType() != type || reply->getTicketId() != ticket_id) {
            return Result::InvalidReply;
        }
    }
    std::vector<int64_t> mentions;
    if (!TicketValidateMentions(target.org_id, input.mentioned_user_ids, mentions, db)) {
        return Result::InvalidMention;
    }
    Result rate_result = TicketCheckCommentRateLimit(type, ticket_id, viewer.user_id);
    if (rate_result != Result::Ok) {
        return rate_result;
    }

    auto comment = std::make_shared<DB::TicketCommentInfo>();
    int64_t now = chen::TimeUtil::GetCurrentSec();
    comment->setTicketType(type);
    comment->setTicketId(ticket_id);
    comment->setOrgId(target.org_id);
    comment->setAuthorId(viewer.user_id);
    comment->setContent(content);
    comment->setReplyToId(input.reply_to_id);
    comment->setIsDeleted(0);
    comment->setCreateTime(now);
    comment->setUpdateTime(now);

    auto trans = db->openTransaction();
    if (!trans) {
        return Result::DbError;
    }
    if (DB::TicketCommentInfoDao::Insert(comment, db) != 0) {
        trans->rollback();
        return Result::DbError;
    }
    if (!TicketInsertMentions(db, comment->getId(), type, ticket_id, target.org_id, mentions)) {
        trans->rollback();
        return Result::DbError;
    }
    if (!trans->commit()) {
        return Result::DbError;
    }

    if (!TicketBuildCommentView(comment, out, db)) {
        return Result::DbError;
    }
    // 评论者首次评论自动关注；用户主动取关后不再因为继续评论而恢复关注。
    TicketEnsureWatcher(type, ticket_id, target.org_id, viewer.user_id, false, db);
    // 被 @ 会自动恢复关注（首次被 @ 也会自动关注）。
    for (int64_t user_id : mentions) {
        TicketEnsureWatcher(type, ticket_id, target.org_id, user_id, true, db);
    }

    std::string excerpt = TicketTruncateUtf8(content, kTicketCommentExcerptLength);
    std::vector<int64_t> watchers = TicketListWatchers(type, ticket_id, db);
    std::set<int64_t> mentioned_set(mentions.begin(), mentions.end());
    for (int64_t user_id : watchers) {
        if (user_id <= 0 || user_id == viewer.user_id || mentioned_set.count(user_id)) {
            continue;
        }
        if (!TicketIsActiveMember(target.org_id, user_id, db)) {
            continue;
        }
        std::map<std::string, std::string> params;
        params["title"] = target.title;
        params["commenter"] = TicketUserName(viewer.user_id);
        params["excerpt"] = excerpt;
        TicketSendNotification(
            user_id, viewer.user_id, "ticket_comment", "notification.ticket_comment.title",
            "notification.ticket_comment.content", type, ticket_id, target.org_id, comment->getId(), params);
    }
    for (int64_t user_id : mentions) {
        if (user_id == viewer.user_id) {
            continue;
        }
        std::map<std::string, std::string> params;
        params["title"] = target.title;
        params["commenter"] = TicketUserName(viewer.user_id);
        params["excerpt"] = excerpt;
        TicketSendNotification(
            user_id, viewer.user_id, "ticket_mention", "notification.ticket_mention.title",
            "notification.ticket_mention.content", type, ticket_id, target.org_id, comment->getId(), params);
    }
    return Result::Ok;
}

TicketCollaborationService::Result TicketCollaborationService::UpdateComment(
    const Viewer& viewer,
    const std::string& type,
    int64_t ticket_id,
    int64_t comment_id,
    const TicketCommentUpdateInput& input,
    TicketCommentView& out)
{
    out = TicketCommentView{};
    TicketTarget target;
    Result target_result = ResolveTarget(viewer, type, ticket_id, target);
    if (target_result != Result::Ok) {
        return target_result;
    }
    std::string content = TicketTrim(input.content);
    if (content.empty() || TicketUtf8Length(content) > static_cast<size_t>(kTicketCommentMaxLength)) {
        return Result::InvalidContent;
    }
    auto db = GetDB();
    if (!db) {
        return Result::DbError;
    }
    auto comment = DB::TicketCommentInfoDao::Query(comment_id, db);
    if (!comment || comment->getIsDeleted() || comment->getTicketType() != type
        || comment->getTicketId() != ticket_id) {
        return Result::CommentNotFound;
    }
    if (comment->getAuthorId() != viewer.user_id) {
        return Result::CommentForbidden;
    }
    std::vector<int64_t> old_mentions;
    if (!TicketLoadMentions(comment_id, old_mentions, db)) {
        return Result::DbError;
    }
    std::vector<int64_t> new_mentions;
    if (input.has_mentioned_user_ids) {
        if (!TicketValidateMentions(target.org_id, input.mentioned_user_ids, new_mentions, db)) {
            return Result::InvalidMention;
        }
    } else {
        new_mentions = old_mentions;
    }

    comment->setContent(content);
    comment->setUpdateTime(chen::TimeUtil::GetCurrentSec());
    auto trans = db->openTransaction();
    if (!trans) {
        return Result::DbError;
    }
    if (DB::TicketCommentInfoDao::Update(comment, db) != 0) {
        trans->rollback();
        return Result::DbError;
    }
    if (input.has_mentioned_user_ids) {
        for (int64_t old_id : old_mentions) {
            std::vector<DB::TicketCommentMentionInfo::ptr> old_rows;
            auto qb = DB::TicketCommentMentionInfoDao::newQuery();
            if (!qb) {
                trans->rollback();
                return Result::DbError;
            }
            qb->where("comment_id", "=", comment_id);
            if (DB::TicketCommentMentionInfoDao::QueryByBuilder(old_rows, qb, db) != 0) {
                trans->rollback();
                return Result::DbError;
            }
            for (const auto& row : old_rows) {
                if (row->getUserId() == old_id && DB::TicketCommentMentionInfoDao::DeleteById(row->getId(), db) != 0) {
                    trans->rollback();
                    return Result::DbError;
                }
            }
        }
        if (!TicketInsertMentions(db, comment_id, type, ticket_id, target.org_id, new_mentions)) {
            trans->rollback();
            return Result::DbError;
        }
    }
    if (!trans->commit()) {
        return Result::DbError;
    }

    if (!TicketBuildCommentView(comment, out, db)) {
        return Result::DbError;
    }
    std::set<int64_t> old_set(old_mentions.begin(), old_mentions.end());
    std::string excerpt = TicketTruncateUtf8(content, kTicketCommentExcerptLength);
    for (int64_t user_id : new_mentions) {
        if (old_set.count(user_id)) {
            continue;
        }
        TicketEnsureWatcher(type, ticket_id, target.org_id, user_id, true, db);
        if (user_id == viewer.user_id) {
            continue;
        }
        std::map<std::string, std::string> params;
        params["title"] = target.title;
        params["commenter"] = TicketUserName(viewer.user_id);
        params["excerpt"] = excerpt;
        TicketSendNotification(
            user_id, viewer.user_id, "ticket_mention", "notification.ticket_mention.title",
            "notification.ticket_mention.content", type, ticket_id, target.org_id, comment_id, params);
    }
    return Result::Ok;
}

TicketCollaborationService::Result TicketCollaborationService::DeleteComment(
    const Viewer& viewer,
    const std::string& type,
    int64_t ticket_id,
    int64_t comment_id)
{
    TicketTarget target;
    Result target_result = ResolveTarget(viewer, type, ticket_id, target);
    if (target_result != Result::Ok) {
        return target_result;
    }
    auto db = GetDB();
    if (!db) {
        return Result::DbError;
    }
    auto comment = DB::TicketCommentInfoDao::Query(comment_id, db);
    if (!comment || comment->getIsDeleted() || comment->getTicketType() != type
        || comment->getTicketId() != ticket_id) {
        return Result::CommentNotFound;
    }
    if (comment->getAuthorId() != viewer.user_id && !CanDeleteAnyComment(viewer, target.org_id)) {
        return Result::CommentForbidden;
    }
    comment->setIsDeleted(1);
    comment->setUpdateTime(chen::TimeUtil::GetCurrentSec());
    if (DB::TicketCommentInfoDao::Update(comment, db) != 0) {
        return Result::DbError;
    }
    return Result::Ok;
}

TicketCollaborationService::Result TicketCollaborationService::ListActivities(
    const Viewer& viewer,
    const std::string& type,
    int64_t ticket_id,
    int32_t offset,
    int32_t limit,
    std::vector<DB::TicketActivityInfo::ptr>& out,
    int64_t& total)
{
    out.clear();
    total = 0;
    TicketTarget target;
    Result target_result = ResolveTarget(viewer, type, ticket_id, target);
    if (target_result != Result::Ok) {
        return target_result;
    }
    auto db = GetDB();
    if (!db) {
        return Result::DbError;
    }
    auto qb = DB::TicketActivityInfoDao::newQuery();
    if (!qb) {
        return Result::DbError;
    }
    qb->where("ticket_type", "=", type);
    qb->where("ticket_id", "=", ticket_id);
    qb->orderBy("id", "DESC");
    if (DB::TicketActivityInfoDao::QueryByBuilderPages(out, total, qb, offset, limit, db) != 0) {
        return Result::DbError;
    }
    return Result::Ok;
}

TicketCollaborationService::Result TicketCollaborationService::SetWatching(
    const Viewer& viewer,
    const std::string& type,
    int64_t ticket_id,
    bool watching,
    TicketCollaborationStats& out)
{
    out = TicketCollaborationStats{};
    TicketTarget target;
    Result target_result = ResolveTarget(viewer, type, ticket_id, target);
    if (target_result != Result::Ok) {
        return target_result;
    }
    auto db = GetDB();
    if (!db) {
        return Result::DbError;
    }
    auto qb = DB::TicketWatcherInfoDao::newQuery();
    if (!qb) {
        return Result::DbError;
    }
    qb->where("ticket_type", "=", type);
    qb->where("ticket_id", "=", ticket_id);
    qb->where("user_id", "=", viewer.user_id);
    std::vector<DB::TicketWatcherInfo::ptr> rows;
    if (DB::TicketWatcherInfoDao::QueryByBuilder(rows, qb, db) != 0) {
        return Result::DbError;
    }
    if (watching) {
        bool active = false;
        for (const auto& row : rows) {
            if (row->getIsDeleted() == 0) {
                active = true;
                break;
            }
        }
        if (!active && !rows.empty()) {
            auto info = rows.front();
            info->setIsDeleted(0);
            if (DB::TicketWatcherInfoDao::Update(info, db) != 0) {
                return Result::DbError;
            }
        } else if (!active) {
            auto info = std::make_shared<DB::TicketWatcherInfo>();
            info->setTicketType(type);
            info->setTicketId(ticket_id);
            info->setOrgId(target.org_id);
            info->setUserId(viewer.user_id);
            info->setIsDeleted(0);
            info->setCreateTime(chen::TimeUtil::GetCurrentSec());
            if (DB::TicketWatcherInfoDao::Insert(info, db) != 0) {
                return Result::DbError;
            }
        }
    } else if (!rows.empty()) {
        for (const auto& row : rows) {
            if (row->getIsDeleted() != 0) {
                continue;
            }
            row->setIsDeleted(1);
            if (DB::TicketWatcherInfoDao::Update(row, db) != 0) {
                return Result::DbError;
            }
        }
    }
    if (!TicketFillStats(type, ticket_id, viewer.user_id, out, db)) {
        return Result::DbError;
    }
    return Result::Ok;
}

TicketCollaborationService::Result TicketCollaborationService::GetStats(
    const Viewer& viewer,
    const std::string& type,
    int64_t ticket_id,
    TicketCollaborationStats& out)
{
    out = TicketCollaborationStats{};
    TicketTarget target;
    Result target_result = ResolveTarget(viewer, type, ticket_id, target);
    if (target_result != Result::Ok) {
        return target_result;
    }
    auto db = GetDB();
    if (!db) {
        return Result::DbError;
    }
    if (!TicketFillStats(type, ticket_id, viewer.user_id, out, db)) {
        return Result::DbError;
    }
    return Result::Ok;
}

bool TicketCollaborationService::CanDeleteAnyComment(const Viewer& viewer, int64_t org_id)
{
    if (!viewer.valid()) {
        return false;
    }
    auto db = GetDB();
    if (!db) {
        return false;
    }
    OrgScope scope;
    if (!AccessScopeResolver::ResolveOrgs(scope, viewer, db)) {
        return false;
    }
    return viewer.is_platform_admin || scope.allows(org_id, OrgRole::DEV_LEAD);
}

std::string TicketCollaborationService::TicketPath(const std::string& type, int64_t ticket_id, int64_t comment_id)
{
    std::string path;
    if (type == "requirement") {
        path = "/rd/requirements/" + std::to_string(ticket_id);
    } else if (type == "bug") {
        path = "/rd/bugs/" + std::to_string(ticket_id);
    } else {
        path = "/rd/tasks/" + std::to_string(ticket_id);
    }
    if (comment_id > 0) {
        path += "?comment=" + std::to_string(comment_id);
    }
    return path;
}

TicketSnapshot TicketCollaborationService::SnapshotRequirement(const DB::RequirementInfo::ptr& info)
{
    TicketSnapshot snapshot;
    if (!info) {
        return snapshot;
    }
    snapshot.type = "requirement";
    snapshot.id = info->getId();
    snapshot.org_id = info->getOrgId();
    snapshot.creator_id = info->getCreatorId();
    snapshot.assignee_id = info->getAssigneeId();
    snapshot.status = info->getStatus();
    snapshot.priority = info->getPriority();
    snapshot.deadline = info->getDeadline();
    snapshot.title = info->getTitle();
    snapshot.description = info->getDescription();
    snapshot.iteration = info->getIteration();
    snapshot.category = info->getCategory();
    return snapshot;
}

TicketSnapshot TicketCollaborationService::SnapshotBug(const DB::BugInfo::ptr& info)
{
    TicketSnapshot snapshot;
    if (!info) {
        return snapshot;
    }
    snapshot.type = "bug";
    snapshot.id = info->getId();
    snapshot.org_id = info->getOrgId();
    snapshot.creator_id = info->getCreatorId();
    snapshot.assignee_id = info->getAssigneeId();
    snapshot.status = info->getStatus();
    snapshot.priority = info->getPriority();
    snapshot.severity = info->getSeverity();
    snapshot.requirement_id = info->getRequirementId();
    snapshot.title = info->getTitle();
    snapshot.description = info->getDescription();
    return snapshot;
}

TicketSnapshot TicketCollaborationService::SnapshotTask(const DB::TaskInfo::ptr& info)
{
    TicketSnapshot snapshot;
    if (!info) {
        return snapshot;
    }
    snapshot.type = "task";
    snapshot.id = info->getId();
    snapshot.org_id = info->getOrgId();
    snapshot.creator_id = info->getCreatorId();
    snapshot.assignee_id = info->getAssigneeId();
    snapshot.status = info->getStatus();
    snapshot.priority = info->getPriority();
    snapshot.deadline = info->getDeadline();
    snapshot.requirement_id = info->getRequirementId();
    snapshot.bug_id = info->getBugId();
    snapshot.title = info->getTitle();
    snapshot.description = info->getDescription();
    return snapshot;
}

void TicketCollaborationService::OnTicketSaved(
    const Viewer& viewer,
    const TicketSnapshot& before,
    const TicketSnapshot& after)
{
    if (!viewer.valid() || after.id <= 0 || !IsValidTicketType(after.type)) {
        return;
    }
    auto db = GetDB();
    if (!db) {
        return;
    }
    bool created = before.id == 0;
    if (created) {
        TicketEnsureWatcher(after.type, after.id, after.org_id, after.creator_id, true, db);
        if (after.assignee_id > 0) {
            TicketEnsureWatcher(after.type, after.id, after.org_id, after.assignee_id, true, db);
        }
    } else if (after.assignee_id != before.assignee_id && after.assignee_id > 0) {
        // 取关后只有再次被指派（或再次被 @）才恢复关注；普通编辑不会恢复。
        TicketEnsureWatcher(after.type, after.id, after.org_id, after.assignee_id, true, db);
    }
    if (created) {
        TicketRecordCreated(after, viewer, db);
    } else {
        TicketRecordChanges(before, after, viewer, db);
    }
    std::set<int64_t> notified;
    if (after.assignee_id != before.assignee_id && after.assignee_id > 0 && after.assignee_id != viewer.user_id) {
        TicketNotifyAssignee(after, viewer, db);
        notified.insert(after.assignee_id);
    }
    if (!created) {
        TicketNotifyStatusChanged(before, after, viewer, db, notified);
    }
}

void TicketCollaborationService::OnTicketDeleted(const Viewer& viewer, const TicketSnapshot& before)
{
    if (!viewer.valid() || before.id <= 0 || !IsValidTicketType(before.type)) {
        return;
    }
    auto db = GetDB();
    if (!db) {
        return;
    }
    Json::Value meta(Json::objectValue);
    meta["title"] = before.title;
    TicketAppendActivity(
        db, before.type, before.id, before.org_id, viewer.user_id, "deleted", "", "", "",
        chen::JsonUtil::ToString(meta));
}

bool TicketCollaborationService::BackfillWatchers()
{
    auto db = GetDB();
    if (!db) {
        return false;
    }
    int64_t inserted = 0;
    if (!TicketBackfillWatchersForTable("requirement", "requirement", db, inserted)) {
        return false;
    }
    if (!TicketBackfillWatchersForTable("bug", "bug", db, inserted)) {
        return false;
    }
    if (!TicketBackfillWatchersForTable("task", "task", db, inserted)) {
        return false;
    }
    INFO(LOG_ROOT()) << "ticket watcher backfill finished, inserted=" << inserted;
    return true;
}

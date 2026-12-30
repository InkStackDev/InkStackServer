/**
 * @file TicketCollaborationService.hpp
 * @brief 工单协作用例：评论、提及、活动、关注与通知
 * @author Christins
 * @date 2026-12-21
 * @copyright Apache 2.0
 */
#pragma once

#include "../Domain/AccessTypes.hpp"

#include "DB/BugInfo.hpp"
#include "DB/RequirementInfo.hpp"
#include "DB/TaskInfo.hpp"
#include "DB/TicketActivityInfo.hpp"
#include "DB/TicketCommentInfo.hpp"

#include <cstdint>
#include <string>
#include <vector>

struct TicketTarget {
    std::string type;
    int64_t id = 0;
    int64_t org_id = 0;
    int64_t creator_id = 0;
    int64_t assignee_id = 0;
    std::string title;
};

struct TicketSnapshot {
    std::string type;
    int64_t id = 0;
    int64_t org_id = 0;
    int64_t creator_id = 0;
    int64_t assignee_id = 0;
    int32_t status = 0;
    int32_t priority = 0;
    int32_t severity = 0;
    int64_t deadline = 0;
    int64_t requirement_id = 0;
    int64_t bug_id = 0;
    std::string title;
    std::string description;
    std::string iteration;
    std::string category;
};

struct TicketCommentInput {
    std::string content;
    int64_t reply_to_id = 0;
    std::vector<int64_t> mentioned_user_ids;
};

struct TicketCommentUpdateInput {
    std::string content;
    bool has_mentioned_user_ids = false;
    std::vector<int64_t> mentioned_user_ids;
};

struct TicketCommentView {
    DB::TicketCommentInfo::ptr comment;
    DB::TicketCommentInfo::ptr reply_to;
    std::vector<int64_t> mentioned_user_ids;
};

struct TicketCollaborationStats {
    bool is_watching = false;
    int64_t watcher_count = 0;
    int64_t comment_count = 0;
};

class TicketCollaborationService {
public:
    enum class Result {
        Ok,
        InvalidType,
        TicketNotFound,
        AccessDenied,
        InvalidContent,
        InvalidReply,
        InvalidMention,
        CommentNotFound,
        CommentForbidden,
        TooFrequent,
        RedisError,
        DbError
    };

    static bool IsValidTicketType(const std::string& type);

    static Result ResolveTarget(const Viewer& viewer, const std::string& type, int64_t ticket_id, TicketTarget& out);

    static Result ListComments(
        const Viewer& viewer,
        const std::string& type,
        int64_t ticket_id,
        int32_t offset,
        int32_t limit,
        std::vector<TicketCommentView>& out,
        int64_t& total);

    static Result CreateComment(
        const Viewer& viewer,
        const std::string& type,
        int64_t ticket_id,
        const TicketCommentInput& input,
        TicketCommentView& out);

    static Result UpdateComment(
        const Viewer& viewer,
        const std::string& type,
        int64_t ticket_id,
        int64_t comment_id,
        const TicketCommentUpdateInput& input,
        TicketCommentView& out);

    static Result DeleteComment(const Viewer& viewer, const std::string& type, int64_t ticket_id, int64_t comment_id);

    static Result ListActivities(
        const Viewer& viewer,
        const std::string& type,
        int64_t ticket_id,
        int32_t offset,
        int32_t limit,
        std::vector<DB::TicketActivityInfo::ptr>& out,
        int64_t& total);

    static Result SetWatching(
        const Viewer& viewer,
        const std::string& type,
        int64_t ticket_id,
        bool watching,
        TicketCollaborationStats& out);

    static Result GetStats(
        const Viewer& viewer,
        const std::string& type,
        int64_t ticket_id,
        TicketCollaborationStats& out);

    static bool CanDeleteAnyComment(const Viewer& viewer, int64_t org_id);

    static TicketSnapshot SnapshotRequirement(const DB::RequirementInfo::ptr& info);
    static TicketSnapshot SnapshotBug(const DB::BugInfo::ptr& info);
    static TicketSnapshot SnapshotTask(const DB::TaskInfo::ptr& info);

    static void OnTicketSaved(const Viewer& viewer, const TicketSnapshot& before, const TicketSnapshot& after);

    static void OnTicketDeleted(const Viewer& viewer, const TicketSnapshot& before);

    static std::string TicketPath(const std::string& type, int64_t ticket_id, int64_t comment_id = 0);

    /**
     * @brief 回填历史工单的创建者、负责人关注关系（幂等，不会恢复已取关的关系）
     * @return 全部扫描成功返回 true
     */
    static bool BackfillWatchers();
};

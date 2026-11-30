/**
 * @file DashboardService.hpp
 * @brief 管理端仪表盘查询用例
 * @author Christins
 * @date 2026-11-22
 * @copyright Apache 2.0
 */
#pragma once

#include <Chen/DB/DB.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

class DashboardService {
public:
    struct Stats {
        int64_t total_users = 0;
        double total_users_change = 0;
        int64_t total_articles = 0;
        double total_articles_change = 0;
        int64_t total_comments = 0;
        double total_comments_change = 0;
        int64_t today_visits = 0;
        double today_visits_change = 0;
        int64_t new_users_today = 0;
        double new_users_today_change = 0;
    };

    struct Trend {
        int32_t num_buckets = 0;
        int64_t period_start = 0;
        int64_t bucket_sec = 0;
        std::vector<int64_t> buckets;
    };

    struct Activity {
        std::string type;
        std::string title;
        std::string title_id;
        std::map<std::string, std::string> params;
        int64_t create_time = 0;
    };

    struct RecentUser {
        std::string name;
        std::string avatar;
        int32_t role = 0;
        int32_t state = 0;
    };

    struct WorkbenchDay {
        std::string date;
        int64_t count = 0;
    };

    struct WorkbenchArticle {
        int64_t id = 0;
        std::string title;
        std::string author;
        std::string author_avatar;
        int64_t publish_time = 0;
    };

    struct WorkbenchComment {
        int64_t id = 0;
        std::string content;
        int64_t created_at = 0;
        int64_t author_id = 0;
        std::string author_name;
        std::string author_avatar;
        int64_t article_id = 0;
        std::string article_title;
    };

    struct WorkbenchFeedback {
        int64_t id = 0;
        std::string type;
        std::string content;
        std::string user_name;
        std::string user_avatar;
        int64_t created_at = 0;
    };

    struct Workbench {
        int64_t generated_at = 0;
        int32_t weeks = 0;
        std::string start_date;
        std::string end_date;
        std::string timezone;

        int64_t pending_review = 0;
        int64_t published = 0;
        int64_t published_this_week = 0;
        int64_t rejected = 0;

        std::vector<WorkbenchDay> days;
        int64_t heat_total = 0;
        int64_t longest_streak = 0;
        int64_t max_count = 0;

        std::vector<WorkbenchArticle> recent_articles;

        int64_t pending_comment_total = 0;
        std::vector<WorkbenchComment> pending_comments;

        int64_t feedback_total = 0;
        std::vector<WorkbenchFeedback> latest_feedback;

        Stats kpis;
    };

    static bool GetStats(Stats& out);

    static bool GetTrend(int32_t period, Trend& out);

    static bool GetActivities(int32_t limit, std::vector<Activity>& out);

    static bool GetRecentUsers(int32_t limit, std::vector<RecentUser>& out);

    /**
     * @brief 管理端内容工作台首屏聚合数据
     * @param weeks 热力图周数，范围 1–12
     */
    static bool GetWorkbench(int32_t weeks, Workbench& out);

private:
    static bool GetStats(Stats& out, const chen::IDB::ptr& conn);
};

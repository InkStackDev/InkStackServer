#include "DashboardService.hpp"

#include "../Domain/CommentTypes.hpp"
#include "../I18n/MessageCatalog.hpp"
#include "../Repository/ArticleQueryRepository.hpp"
#include "../Repository/ArticleRepository.hpp"
#include "../Repository/CommentQueryRepository.hpp"
#include "../Repository/FeedbackRepository.hpp"
#include "../Repository/UserRepository.hpp"
#include "../Util/Util.hpp"

#include <Chen/Util/TimeUtil.hpp>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <utility>

static constexpr int32_t kShanghaiOffsetSec = 8 * 3600;

static std::string ShanghaiDate(int64_t day_index)
{
    return chen::TimeUtil::Time2StrSec(day_index * 86400 - kShanghaiOffsetSec, "%Y-%m-%d", kShanghaiOffsetSec);
}

static double PctChange(int64_t cur, int64_t prev)
{
    if (prev == 0) {
        return cur > 0 ? 100.0 : 0.0;
    }
    double value = static_cast<double>(cur - prev) * 100.0 / static_cast<double>(prev);
    return std::round(value * 10.0) / 10.0;
}

bool DashboardService::GetStats(Stats& out)
{
    auto db = GetDB();
    if (!db) {
        return false;
    }
    return GetStats(out, db);
}

bool DashboardService::GetStats(Stats& out, const chen::IDB::ptr& db)
{
    out = Stats{};
    if (!db) {
        return false;
    }

    int64_t now = chen::TimeUtil::GetCurrentSec();
    int64_t today_start = now - (now % 86400);
    int64_t yesterday_start = today_start - 86400;
    int64_t week_ago_start = today_start - 7 * 86400;
    int64_t two_weeks_ago_start = today_start - 14 * 86400;

    auto signup = UserRepository::GetSignupStats(week_ago_start, two_weeks_ago_start, today_start, yesterday_start, db);
    out.total_users = signup.total;
    out.new_users_today = signup.today;

    auto article_stats = ArticleQueryRepository::GetStats(0, -1, 0, "", db);
    out.total_articles = article_stats.total;
    auto article_activity =
        ArticleQueryRepository::GetActivityStats(week_ago_start, two_weeks_ago_start, today_start, yesterday_start, db);

    auto comment_stats = CommentQueryRepository::GetStats(db);
    out.total_comments = comment_stats.total;
    auto comment_activity =
        CommentQueryRepository::GetActivityStats(week_ago_start, two_weeks_ago_start, today_start, yesterday_start, db);

    int64_t today_visits = signup.today + article_activity.today + comment_activity.today;
    int64_t yesterday_visits = signup.yesterday + article_activity.yesterday + comment_activity.yesterday;

    out.total_users_change = PctChange(signup.this_week, signup.last_week);
    out.total_articles_change = PctChange(article_activity.this_week, article_activity.last_week);
    out.total_comments_change = PctChange(comment_activity.this_week, comment_activity.last_week);
    out.today_visits = today_visits;
    out.today_visits_change = PctChange(today_visits, yesterday_visits);
    out.new_users_today_change = PctChange(signup.today, signup.yesterday);
    return true;
}

bool DashboardService::GetTrend(int32_t period, Trend& out)
{
    out = Trend{};
    auto db = GetDB();
    if (!db) {
        return false;
    }

    if (period != 7 && period != 30 && period != 90) {
        period = 7;
    }
    int64_t now = time(0);
    int64_t today_start = now - (now % 86400);
    if (period == 90) {
        out.num_buckets = 13;
        out.bucket_sec = 7 * 86400;
        out.period_start = today_start - (out.num_buckets - 1) * out.bucket_sec;
    } else {
        out.num_buckets = period;
        out.bucket_sec = 86400;
        out.period_start = today_start - (period - 1) * 86400;
    }
    out.buckets.assign(out.num_buckets, 0);

    std::vector<int64_t> ids;
    UserRepository::GetAllIds(ids, true, db);
    for (auto id : ids) {
        auto user = UserRepository::Get(id, db);
        if (!user) {
            continue;
        }
        int64_t ts = user->getCreateTime();
        if (ts >= out.period_start) {
            int32_t idx = (ts - out.period_start) / out.bucket_sec;
            if (idx < out.num_buckets) {
                out.buckets[idx]++;
            }
        }
    }

    std::vector<DB::ArticleInfo::ptr> articles;
    ArticleQueryRepository::ListByPages(articles, 0, 0, 0, -1, 0, 0x7FFFFFFF, true, db);
    for (const auto& article : articles) {
        int64_t ts = article->getCreateTime();
        if (ts >= out.period_start) {
            int32_t idx = (ts - out.period_start) / out.bucket_sec;
            if (idx < out.num_buckets) {
                out.buckets[idx]++;
            }
        }
    }

    std::vector<DB::CommentInfo::ptr> comments;
    CommentQueryRepository::ListByAdmin(comments, 1, 0x7FFFFFFFLL, 0, "", 0, -1, db);
    for (const auto& comment : comments) {
        int64_t ts = comment->getCreateTime();
        if (ts >= out.period_start) {
            int32_t idx = (ts - out.period_start) / out.bucket_sec;
            if (idx < out.num_buckets) {
                out.buckets[idx]++;
            }
        }
    }
    return true;
}

bool DashboardService::GetActivities(int32_t limit, std::vector<Activity>& out)
{
    out.clear();
    auto db = GetDB();
    if (!db) {
        return false;
    }
    if (limit <= 0) {
        limit = 5;
    }
    int32_t fetch_count = limit * 2;

    std::vector<int64_t> ids;
    UserRepository::GetAllIds(ids, true, db);
    std::vector<DB::UserInfo::ptr> users;
    for (auto id : ids) {
        auto user = UserRepository::Get(id, db);
        if (user) {
            users.push_back(user);
        }
    }
    std::sort(users.begin(), users.end(), [](const auto& a, const auto& b) {
        return a->getCreateTime() > b->getCreateTime();
    });
    for (size_t i = 0; i < users.size() && i < (size_t)fetch_count; i++) {
        Activity activity;
        activity.type = "user_register";
        activity.title_id = "dashboard.activity.user_register";
        activity.params["name"] = users[i]->getName();
        activity.title = MessageCatalogRegistry::GetInstance()->render(
            MessageCatalogRegistry::GetInstance()->DefaultLanguage(), activity.title_id, activity.params);
        activity.create_time = users[i]->getCreateTime();
        out.push_back(std::move(activity));
    }

    std::vector<DB::ArticleInfo::ptr> articles;
    ArticleQueryRepository::ListByPages(articles, 0, 0, 0, -1, 0, 0x7FFFFFFF, true, db);
    std::sort(articles.begin(), articles.end(), [](const auto& a, const auto& b) {
        return a->getCreateTime() > b->getCreateTime();
    });
    for (size_t i = 0; i < articles.size() && i < (size_t)fetch_count; i++) {
        Activity activity;
        activity.type = "article_publish";
        auto author = UserRepository::Get(articles[i]->getUserId(), db);
        std::string author_name = author ? author->getName() : "Unknown";
        activity.title_id = "dashboard.activity.article_publish";
        activity.params["author"] = author_name;
        activity.params["title"] = articles[i]->getTitle();
        activity.title = MessageCatalogRegistry::GetInstance()->render(
            MessageCatalogRegistry::GetInstance()->DefaultLanguage(), activity.title_id, activity.params);
        activity.create_time = articles[i]->getCreateTime();
        out.push_back(std::move(activity));
    }

    std::vector<DB::CommentInfo::ptr> comments;
    CommentQueryRepository::ListByAdmin(comments, 1, fetch_count, 0, "", 0, -1, db);
    for (const auto& comment : comments) {
        Activity activity;
        activity.type = "comment_create";
        auto commenter = UserRepository::Get(comment->getUserId(), db);
        std::string commenter_name = commenter ? commenter->getName() : "Unknown";
        auto article = ArticleRepository::Get(comment->getArticleId(), db);
        std::string article_title = article ? article->getTitle() : "Unknown";
        activity.title_id = "dashboard.activity.comment_create";
        activity.params["commenter"] = commenter_name;
        activity.params["title"] = article_title;
        activity.title = MessageCatalogRegistry::GetInstance()->render(
            MessageCatalogRegistry::GetInstance()->DefaultLanguage(), activity.title_id, activity.params);
        activity.create_time = comment->getCreateTime();
        out.push_back(std::move(activity));
    }

    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        return a.create_time > b.create_time;
    });
    if ((int32_t)out.size() > limit) {
        out.resize(limit);
    }
    return true;
}

bool DashboardService::GetRecentUsers(int32_t limit, std::vector<RecentUser>& out)
{
    out.clear();
    auto db = GetDB();
    if (!db) {
        return false;
    }
    if (limit <= 0) {
        limit = 5;
    }

    std::vector<int64_t> ids;
    UserRepository::GetAllIds(ids, true, db);
    std::vector<DB::UserInfo::ptr> users;
    for (auto id : ids) {
        auto user = UserRepository::Get(id, db);
        if (user) {
            users.push_back(user);
        }
    }
    std::sort(users.begin(), users.end(), [](const auto& a, const auto& b) {
        return a->getCreateTime() > b->getCreateTime();
    });
    if ((int32_t)users.size() > limit) {
        users.resize(limit);
    }
    for (const auto& user : users) {
        RecentUser item;
        item.name = user->getName();
        item.avatar = user->getAvatar();
        item.role = user->getRole();
        item.state = user->getState();
        out.push_back(std::move(item));
    }
    return true;
}

bool DashboardService::GetWorkbench(int32_t weeks, Workbench& out)
{
    out = Workbench{};
    if (weeks < 1 || weeks > 12) {
        weeks = 5;
    }

    auto db = GetDB();
    if (!db) {
        return false;
    }

    int64_t now = chen::TimeUtil::GetCurrentSec();
    int64_t today_index = (now + kShanghaiOffsetSec) / 86400;
    int64_t weekday = (today_index + 3) % 7; // 1970-01-01 是周四，周一为 0
    int64_t week_start_index = today_index - weekday;
    int64_t start_index = week_start_index - (weeks - 1) * 7;
    int64_t start_ts = start_index * 86400 - kShanghaiOffsetSec;
    int64_t end_ts = now + 1;

    out.generated_at = now;
    out.weeks = weeks;
    out.start_date = ShanghaiDate(start_index);
    out.end_date = ShanghaiDate(today_index);
    out.timezone = "Asia/Shanghai";

    std::vector<std::pair<int64_t, int64_t>> rows;
    if (!ArticleQueryRepository::CountPublishedByDay(start_ts, end_ts, rows, db)) {
        return false;
    }
    std::map<int64_t, int64_t> counts;
    for (const auto& [day_index, count] : rows) {
        counts[day_index] = count;
    }

    int64_t current_streak = 0;
    for (int64_t day_index = start_index; day_index <= today_index; day_index++) {
        int64_t count = 0;
        auto iter = counts.find(day_index);
        if (iter != counts.end()) {
            count = iter->second;
        }
        WorkbenchDay day;
        day.date = ShanghaiDate(day_index);
        day.count = count;
        out.days.push_back(std::move(day));
        out.heat_total += count;
        if (count > out.max_count) {
            out.max_count = count;
        }
        if (count > 0) {
            current_streak++;
            if (current_streak > out.longest_streak) {
                out.longest_streak = current_streak;
            }
        } else {
            current_streak = 0;
        }
        if (day_index >= week_start_index) {
            out.published_this_week += count;
        }
    }

    auto article_stats = ArticleQueryRepository::GetStats(0, -1, 0, "", db);
    out.pending_review = article_stats.pending;
    out.published = article_stats.published;
    out.rejected = article_stats.rejected;

    std::vector<DB::ArticleInfo::ptr> articles;
    if (!ArticleQueryRepository::ListLatestPublished(3, now, articles, db)) {
        return false;
    }
    for (const auto& article : articles) {
        if (!article) {
            continue;
        }
        WorkbenchArticle item;
        item.id = article->getId();
        item.title = article->getTitle();
        item.publish_time = article->getPublishTime();
        auto author = UserRepository::Get(article->getUserId(), db);
        if (author) {
            item.author = author->getName();
            item.author_avatar = author->getAvatar();
        }
        out.recent_articles.push_back(std::move(item));
    }

    std::vector<DB::CommentInfo::ptr> comments;
    out.pending_comment_total = CommentQueryRepository::ListRecentByStatus(comments, CommentStatus::PENDING, 3, db);
    for (const auto& comment : comments) {
        if (!comment) {
            continue;
        }
        WorkbenchComment item;
        item.id = comment->getId();
        item.content = comment->getContent();
        item.created_at = comment->getCreateTime();
        auto author = UserRepository::Get(comment->getUserId(), db);
        if (author) {
            item.author_id = author->getId();
            item.author_name = author->getName();
            item.author_avatar = author->getAvatar();
        } else {
            item.author_name = "匿名用户";
        }
        item.article_id = comment->getArticleId();
        auto article = ArticleRepository::Get(comment->getArticleId(), db);
        if (article) {
            item.article_title = article->getTitle();
        }
        out.pending_comments.push_back(std::move(item));
    }

    std::vector<DB::UserFeedbackInfo::ptr> feedbacks;
    if (!FeedbackRepository::ListRecent(2, feedbacks, out.feedback_total, db)) {
        return false;
    }
    for (const auto& feedback : feedbacks) {
        if (!feedback) {
            continue;
        }
        WorkbenchFeedback item;
        item.id = feedback->getId();
        item.type = feedback->getType();
        item.content = feedback->getContent();
        item.created_at = feedback->getCreateTime();
        auto user = UserRepository::Get(feedback->getUserId(), db);
        if (user) {
            item.user_name = user->getName();
            item.user_avatar = user->getAvatar();
        }
        out.latest_feedback.push_back(std::move(item));
    }

    return GetStats(out.kpis, db);
}

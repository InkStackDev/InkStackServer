#include "DashboardWorkbenchServlet.hpp"

#include "../../Service/DashboardService.hpp"
#include "../../Util/Util.hpp"

#include <json/json.h>

DashboardWorkbenchServlet::DashboardWorkbenchServlet()
    : BlogAdminServlet("DashboardWorkbenchServlet")
{
}

int32_t DashboardWorkbenchServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        int32_t weeks = request->getParamAs<int32_t>("weeks", 5);
        if (weeks < 1 || weeks > 12) {
            result->setErrno(PARAM_INVALID, "weeks must be between 1 and 12");
            break;
        }

        DashboardService::Workbench workbench;
        if (!DashboardService::GetWorkbench(weeks, workbench)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        result->set("generated_at", workbench.generated_at);

        Json::Value window;
        window["weeks"] = workbench.weeks;
        window["start_date"] = workbench.start_date;
        window["end_date"] = workbench.end_date;
        window["timezone"] = workbench.timezone;
        result->set("window", window);

        Json::Value states;
        states["pending_review"] = workbench.pending_review;
        states["published"] = workbench.published;
        states["published_this_week"] = workbench.published_this_week;
        states["rejected"] = workbench.rejected;
        result->set("states", states);

        Json::Value heatmap;
        Json::Value days(Json::arrayValue);
        for (const auto& day : workbench.days) {
            Json::Value item;
            item["date"] = day.date;
            item["count"] = day.count;
            days.append(item);
        }
        heatmap["days"] = days;
        heatmap["total"] = workbench.heat_total;
        heatmap["longest_streak"] = workbench.longest_streak;
        heatmap["max_count"] = workbench.max_count;
        result->set("heatmap", heatmap);

        Json::Value recent_articles(Json::arrayValue);
        for (const auto& article : workbench.recent_articles) {
            Json::Value item;
            item["id"] = std::to_string(article.id);
            item["title"] = article.title;
            item["author"] = article.author;
            item["author_avatar"] = article.author_avatar;
            item["publish_time"] = article.publish_time;
            recent_articles.append(item);
        }
        result->set("recent_articles", recent_articles);

        Json::Value pending_comments;
        pending_comments["total"] = workbench.pending_comment_total;
        Json::Value comments(Json::arrayValue);
        for (const auto& comment : workbench.pending_comments) {
            Json::Value item;
            item["id"] = std::to_string(comment.id);
            item["content"] = comment.content;
            item["created_at"] = comment.created_at;

            Json::Value author;
            author["id"] = comment.author_id > 0 ? std::to_string(comment.author_id) : "";
            author["name"] = comment.author_name;
            author["avatar"] = comment.author_avatar;
            item["author"] = author;

            Json::Value article;
            article["id"] = comment.article_id > 0 ? std::to_string(comment.article_id) : "";
            article["title"] = comment.article_title;
            item["article"] = article;

            comments.append(item);
        }
        pending_comments["list"] = comments;
        result->set("pending_comments", pending_comments);

        Json::Value latest_feedback;
        latest_feedback["total"] = workbench.feedback_total;
        Json::Value feedbacks(Json::arrayValue);
        for (const auto& feedback : workbench.latest_feedback) {
            Json::Value item;
            item["id"] = std::to_string(feedback.id);
            if (feedback.type == "bug" || feedback.type == "feature" || feedback.type == "other") {
                item["type"] = feedback.type;
            } else {
                item["type"] = "other";
            }
            item["content"] = feedback.content;
            item["user_name"] = feedback.user_name;
            item["user_avatar"] = feedback.user_avatar;
            item["created_at"] = feedback.created_at;
            feedbacks.append(item);
        }
        latest_feedback["list"] = feedbacks;
        result->set("latest_feedback", latest_feedback);

        Json::Value kpis;
        kpis["total_users"] = workbench.kpis.total_users;
        kpis["total_users_change"] = workbench.kpis.total_users_change;
        kpis["total_articles"] = workbench.kpis.total_articles;
        kpis["total_articles_change"] = workbench.kpis.total_articles_change;
        kpis["total_comments"] = workbench.kpis.total_comments;
        kpis["total_comments_change"] = workbench.kpis.total_comments_change;
        kpis["today_visits"] = workbench.kpis.today_visits;
        kpis["today_visits_change"] = workbench.kpis.today_visits_change;
        result->set("kpis", kpis);

        result->setErrno(SUCCESS);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

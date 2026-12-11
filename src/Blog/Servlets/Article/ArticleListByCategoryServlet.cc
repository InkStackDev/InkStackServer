#include "ArticleListByCategoryServlet.hpp"

#include "../../Service/ArticleQueryService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

ArticleListByCategoryServlet::ArticleListByCategoryServlet()
    : BlogServlet("ArticleListByCategoryServlet")
{
}

int32_t ArticleListByCategoryServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        DEFINE_AND_CHECK_TYPE(result, int64_t, category_id, "category_id");
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }

        std::vector<ArticleQueryService::ListItem> articles;
        int64_t total = 0;
        if (!ArticleQueryService::ListByCategory(category_id, page.offset(), page.size, articles, total)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list;
        for (const auto& article : articles) {
            Json::Value item;
            item["id"] = article.id;
            item["author"] = article.author;
            item["author_avatar"] = article.author_avatar;
            item["title"] = article.title;
            item["summary"] = article.summary;
            item["type"] = article.type;
            item["state"] = article.state;
            item["views"] = article.views;
            item["praise"] = article.praise;
            item["favorites"] = article.favorites;
            item["publish_time"] = article.publish_time;
            list.append(item);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

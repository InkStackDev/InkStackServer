#include "ReadLaterListServlet.hpp"

#include "../../Service/ReadLaterService.hpp"
#include "../../Util/Pagination.hpp"

#include <json/json.h>

ReadLaterListServlet::ReadLaterListServlet()
    : BlogLoginedServlet("ReadLaterListServlet")
{
}

int32_t ReadLaterListServlet::handle(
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

        std::vector<ReadLaterService::Item> items;
        int64_t total = 0;
        auto code = ReadLaterService::List(uid, page.offset(), page.size, items, total);
        if (code != ReadLaterService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list(Json::arrayValue);
        for (const auto& item : items) {
            Json::Value node;
            node["article_id"] = static_cast<Json::Int64>(item.article_id);
            node["title"] = item.title;
            node["summary"] = item.summary;
            node["author"] = item.author;
            node["category"] = item.category;
            node["cover"] = item.cover;
            node["date"] = static_cast<Json::Int64>(item.date);
            node["views"] = static_cast<Json::Int64>(item.views);
            node["added_at"] = static_cast<Json::Int64>(item.added_at);
            node["is_read"] = item.is_read;
            list.append(node);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

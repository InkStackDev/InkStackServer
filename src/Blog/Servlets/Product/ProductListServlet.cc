#include "ProductListServlet.hpp"

#include "../../Service/ProductService.hpp"
#include "../../Util/Pagination.hpp"

#include <json/json.h>

ProductListServlet::ProductListServlet()
    : BlogServlet("ProductListServlet")
{
}

int32_t ProductListServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        PageRequest page;
        if (!ParsePageRequest(request, page, result, 20)) {
            break;
        }
        std::string category = request->getParam("category");

        std::vector<ProductService::Item> items;
        int64_t total = 0;
        if (!ProductService::List(category, page.offset(), page.size, items, total)) {
            result->setErrno(INTERNAL_ERROR);
            break;
        }
        Json::Value list(Json::arrayValue);
        for (const auto& item : items) {
            Json::Value node;
            node["id"] = static_cast<Json::Int64>(item.id);
            node["name"] = item.name;
            node["description"] = item.description;
            node["category"] = item.category;
            Json::Value stack(Json::arrayValue);
            for (const auto& tech : item.tech_stack) {
                stack.append(tech);
            }
            node["tech_stack"] = stack;
            node["version"] = item.version;
            node["link"] = item.link;
            node["users"] = static_cast<Json::Int64>(item.users);
            node["cover"] = item.cover;
            node["sort"] = item.sort;
            list.append(node);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

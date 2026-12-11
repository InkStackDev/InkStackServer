#include "OrganizationAdminListsServlet.hpp"

#include "../../Service/OrganizationService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

OrganizationAdminListsServlet::OrganizationAdminListsServlet()
    : BlogAdminServlet("OrganizationAdminListsServlet")
{
}

int32_t OrganizationAdminListsServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }
        int32_t status = request->getParamAs<int32_t>("status", -1);

        std::vector<OrganizationService::OrganizationListItem> orgs;
        int64_t total = 0;
        if (!OrganizationService::ListOrganizations(
                status, static_cast<uint64_t>(page.offset()), static_cast<uint64_t>(page.size), orgs, total)) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list;
        for (const auto& org : orgs) {
            Json::Value item;
            item["id"] = org.id;
            item["name"] = org.name;
            item["status"] = org.status;
            item["type"] = org.type;
            item["description"] = org.description;
            item["count"] = org.member_count;
            item["created_at"] = org.created_at;
            list.append(item);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

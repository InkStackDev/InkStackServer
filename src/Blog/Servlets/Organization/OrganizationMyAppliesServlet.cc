#include "OrganizationMyAppliesServlet.hpp"

#include "../../Service/OrganizationService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

OrganizationMyAppliesServlet::OrganizationMyAppliesServlet()
    : BlogLoginedServlet("OrganizationMyAppliesServlet")
{
}

int32_t OrganizationMyAppliesServlet::handle(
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

        Viewer viewer = getViewer(request);
        if (!viewer.valid()) {
            result->setErrno(NOT_LOGIN);
            break;
        }

        std::vector<OrganizationService::OrganizationApplyView> applies;
        int64_t total = 0;
        auto rt = OrganizationService::ListMyApplies(
            viewer.user_id, static_cast<uint64_t>(page.offset()), static_cast<uint64_t>(page.size), applies, total);
        if (rt == OrganizationService::ListResult::AccessDenied) {
            result->setErrno(ACCESS_DENIED);
            break;
        }
        if (rt != OrganizationService::ListResult::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list;
        for (const auto& apply : applies) {
            Json::Value item;
            item["id"] = apply.id;
            item["user_id"] = apply.user_id;
            item["user_name"] = apply.user_name;
            item["user_avatar"] = apply.user_avatar;
            item["org_name"] = apply.org_name;
            item["org_type"] = apply.org_type;
            item["org_description"] = apply.org_description;
            item["status"] = apply.status;
            item["review_reason"] = apply.review_reason;
            item["created_at"] = apply.created_at;
            item["reviewed_at"] = apply.reviewed_at;
            list.append(item);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

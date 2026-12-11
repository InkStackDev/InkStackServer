#include "OrganizationReposListServlet.hpp"

#include "../../Service/OrganizationRepoService.hpp"
#include "../../Util/Pagination.hpp"
#include "../../Util/Util.hpp"

OrganizationReposListServlet::OrganizationReposListServlet()
    : BlogLoginedServlet("OrganizationReposListServlet")
{
}

int32_t OrganizationReposListServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        DEFINE_AND_CHECK_TYPE(result, int64_t, org_id, "org_id");
        PageRequest page;
        if (!ParsePageRequest(request, page, result)) {
            break;
        }
        Viewer viewer = getViewer(request);
        if (!viewer.valid()) {
            result->setErrno(NOT_LOGIN);
            break;
        }

        std::vector<DB::OrganizationReposInfo::ptr> repos;
        int64_t total = 0;
        auto rt = OrganizationRepoService::List(
            viewer, org_id, static_cast<uint64_t>(page.offset()), static_cast<uint64_t>(page.size), repos, total);
        if (rt == OrganizationRepoService::Result::OrgNotFound) {
            result->setErrno(ORG_NOT_FOUND);
            break;
        }
        if (rt == OrganizationRepoService::Result::NotMember) {
            result->setErrno(ACCESS_DENIED);
            break;
        }
        if (rt != OrganizationRepoService::Result::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list;
        for (const auto& repo : repos) {
            Json::Value item;
            item["id"] = repo->getId();
            item["org_id"] = repo->getOrgId();
            item["name"] = repo->getName();
            item["description"] = repo->getDescription();
            item["url"] = repo->getUrl();
            item["language"] = repo->getLanguage();
            item["stars_count"] = repo->getStarsCount();
            item["sort_order"] = repo->getSortOrder();
            item["created_at"] = repo->getCreateTime();
            item["updated_at"] = repo->getUpdateTime();
            item["has_token"] = !repo->getToken().empty();
            item["sync_status"] = repo->getSyncStatus();
            item["pr_sync_status"] = repo->getPrSyncStatus();
            item["pr_synced_at"] = repo->getPrSyncedAt();
            list.append(item);
        }
        FillPageData(result, page, total, list);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

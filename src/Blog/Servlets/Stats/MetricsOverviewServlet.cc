#include "MetricsOverviewServlet.hpp"

#include "../../Metrics/MetricsService.hpp"

MetricsOverviewServlet::MetricsOverviewServlet()
    : BlogAdminServlet("MetricsOverviewServlet")
{
}

int32_t MetricsOverviewServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        Json::Value data;
        if (!CollectClusterMetrics(data)) {
            result->setErrno(INTERNAL_ERROR);
            break;
        }

        Json::Value history;
        if (CollectMetricsHistory(history)) {
            data["history"] = history["history"];
        } else {
            data["history"] = Json::Value(Json::arrayValue);
        }

        Json::Value instances;
        if (CollectInstanceMetrics(instances)) {
            data["instances"] = instances["instances"];
        } else {
            data["instances"] = Json::Value(Json::arrayValue);
        }

        result->setData(data);
        result->setErrno(SUCCESS);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

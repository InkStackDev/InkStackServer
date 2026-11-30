#include "MetricsInstancesServlet.hpp"

#include "../../Metrics/MetricsService.hpp"

MetricsInstancesServlet::MetricsInstancesServlet()
    : BlogAdminServlet("MetricsInstancesServlet")
{
}

int32_t MetricsInstancesServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        Json::Value data;
        if (!CollectInstanceMetrics(data)) {
            result->setErrno(INTERNAL_ERROR);
            break;
        }

        result->setData(data);
        result->setErrno(SUCCESS);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

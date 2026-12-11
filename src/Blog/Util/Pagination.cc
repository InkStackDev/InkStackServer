#include "Pagination.hpp"

#include <Chen/Util/TypeUtil.hpp>

#include "Util.hpp"

static int32_t ParsePositiveParam(
    chen::http::HttpRequest::ptr request,
    const std::string& name,
    int32_t fallback,
    int32_t max_value,
    bool& valid)
{
    valid = true;
    if (!request || !request->hasParam(name)) {
        return fallback;
    }
    const std::string raw = request->getParam(name);
    if (raw.empty()) {
        return fallback;
    }
    int32_t value = chen::TypeUtil::Atoi(raw);
    if (value <= 0) {
        valid = false;
        return fallback;
    }
    if (value > max_value) {
        value = max_value;
    }
    return value;
}

bool ParsePageRequest(chen::http::HttpRequest::ptr request, PageRequest& out, Result::ptr result, int32_t default_size)
{
    if (default_size <= 0) {
        default_size = 20;
    }
    if (default_size > 100) {
        default_size = 100;
    }

    bool valid = true;
    out.page = ParsePositiveParam(request, "page", 1, 100000, valid);
    if (!valid) {
        result->setErrno(PARAM_INVALID, "page must be a positive integer");
        return false;
    }
    out.size = ParsePositiveParam(request, "size", default_size, 100, valid);
    if (!valid) {
        result->setErrno(PARAM_INVALID, "size must be a positive integer");
        return false;
    }
    return true;
}

void FillPageData(Result::ptr result, const PageRequest& page, int64_t total, const Json::Value& list)
{
    result->set("list", list);
    result->set("total", total);
    result->set("page", static_cast<int64_t>(page.page));
    result->set("size", static_cast<int64_t>(page.size));
    result->set("has_more", total > page.offset() + static_cast<int64_t>(list.size()));
}

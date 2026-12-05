#include "MediaUpdateServlet.hpp"

#include "../../Service/MediaService.hpp"

#include <json/json.h>

#include <Chen/Util/JsonUtil.hpp>

MediaUpdateServlet::MediaUpdateServlet()
    : BlogAdminServlet("MediaUpdateServlet")
{
}

int32_t MediaUpdateServlet::handle(
    chen::http::HttpRequest::ptr request,
    chen::http::HttpResponse::ptr response,
    chen::http::HttpSession::ptr session,
    Result::ptr result)
{
    do {
        int64_t media_id = request->getParamAs<int64_t>("media_id", 0);
        if (media_id <= 0) {
            result->setErrno(PARAM_INVALID);
            break;
        }
        Json::Value body;
        if (!chen::JsonUtil::FromString(body, request->getBody()) || !body.isObject()) {
            result->setErrno(PARAM_INVALID);
            break;
        }

        MediaService::UpdateInput input;
        if (body.isMember("name")) {
            input.has_name = true;
            input.name = body["name"].asString();
            if (input.name.empty()) {
                result->setErrno(PARAM_INVALID);
                break;
            }
        }
        if (body.isMember("alt")) {
            input.has_alt = true;
            input.alt = body["alt"].asString();
        }
        if (body.isMember("description")) {
            input.has_description = true;
            input.description = body["description"].asString();
        }
        if (body.isMember("tags")) {
            input.has_tags = true;
            if (body["tags"].isArray()) {
                for (const auto& tag : body["tags"]) {
                    if (tag.isString()) {
                        input.tags.push_back(tag.asString());
                    }
                }
            }
        }
        if (body.isMember("is_public")) {
            input.has_is_public = true;
            input.is_public = body["is_public"].asBool();
        }

        int updated = 0;
        auto code = MediaService::Update(media_id, input, updated);
        if (code == MediaService::Code::NotFound) {
            result->setErrno(MEDIA_NOT_FOUND);
            break;
        }
        if (code != MediaService::Code::Ok) {
            result->setErrno(MEDIA_UPDATE_FAILED);
            break;
        }
        result->set("updated", updated);
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

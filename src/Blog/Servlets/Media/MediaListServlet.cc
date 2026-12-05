#include "MediaListServlet.hpp"

#include "../../Service/MediaService.hpp"
#include "../../Util/Pagination.hpp"

#include <json/json.h>

MediaListServlet::MediaListServlet()
    : BlogAdminServlet("MediaListServlet")
{
}

int32_t MediaListServlet::handle(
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
        MediaService::Filter filter;
        filter.search = request->getParam("search");
        filter.type = request->getParam("type");
        filter.folder = request->getParam("folder");
        filter.tags = MediaService::SplitTags(request->getParam("tags"));

        std::vector<MediaService::Item> items;
        int64_t total = 0;
        int64_t total_size = 0;
        auto code = MediaService::List(filter, page.offset(), page.size, items, total, total_size);
        if (code == MediaService::Code::Invalid) {
            result->setErrno(MEDIA_INVALID_TYPE);
            break;
        }
        if (code != MediaService::Code::Ok) {
            result->setErrno(DB_OPERATION_FAILED);
            break;
        }

        Json::Value list(Json::arrayValue);
        for (const auto& item : items) {
            Json::Value node;
            node["id"] = static_cast<Json::Int64>(item.id);
            node["name"] = item.name;
            node["original_name"] = item.original_name;
            node["type"] = MediaService::TypeName(item.type);
            node["mime_type"] = item.mime_type;
            node["size"] = static_cast<Json::Int64>(item.size);
            node["url"] = item.url;
            node["thumbnail_url"] = item.thumbnail_url;
            if (item.width > 0 && item.height > 0) {
                Json::Value dimensions;
                dimensions["width"] = item.width;
                dimensions["height"] = item.height;
                node["dimensions"] = dimensions;
            } else {
                node["dimensions"] = Json::Value(Json::nullValue);
            }
            node["duration"] = item.duration > 0 ? Json::Value(item.duration) : Json::Value(Json::nullValue);
            if (item.author_id > 0) {
                Json::Value author;
                author["id"] = static_cast<Json::Int64>(item.author_id);
                author["name"] = item.author_name;
                node["author"] = author;
            } else {
                node["author"] = Json::Value(Json::nullValue);
            }
            node["folder"] = item.folder;
            Json::Value tags(Json::arrayValue);
            for (const auto& tag : item.tags) {
                tags.append(tag);
            }
            node["tags"] = tags;
            node["alt"] = item.alt;
            node["description"] = item.description;
            node["created_at"] = static_cast<Json::Int64>(item.created_at);
            node["updated_at"] = item.updated_at > 0 ? Json::Value(static_cast<Json::Int64>(item.updated_at))
                                                     : Json::Value(Json::nullValue);
            node["downloads"] = static_cast<Json::Int64>(item.downloads);
            node["is_public"] = item.is_public;
            list.append(node);
        }
        FillPageData(result, page, total, list);
        result->set("total_size", static_cast<Json::Int64>(total_size));
    } while (0);

    response->setBody(result->toJsonString());
    return 0;
}

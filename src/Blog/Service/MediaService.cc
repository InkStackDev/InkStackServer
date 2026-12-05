#include "MediaService.hpp"

#include "../Repository/MediaFileRepository.hpp"
#include "../Repository/MediaFolderRepository.hpp"
#include "../Repository/UserRepository.hpp"
#include "../Util/Util.hpp"

#include <Chen/Log/Log.hpp>
#include <Chen/Util/StringUtil.hpp>

static chen::Logger::ptr logger = LOG_ROOT();

const char* MediaService::TypeName(int32_t type)
{
    switch (type) {
    case 1:
        return "image";
    case 2:
        return "video";
    case 3:
        return "document";
    case 4:
        return "archive";
    case 5:
        return "audio";
    default:
        return "other";
    }
}

int32_t MediaService::ParseType(const std::string& type)
{
    if (type.empty()) {
        return 0;
    }
    if (type == "image") {
        return 1;
    }
    if (type == "video") {
        return 2;
    }
    if (type == "document") {
        return 3;
    }
    if (type == "archive") {
        return 4;
    }
    if (type == "audio") {
        return 5;
    }
    if (type == "other") {
        return 6;
    }
    return -1;
}

std::vector<std::string> MediaService::SplitTags(const std::string& tags)
{
    std::vector<std::string> out;
    for (const auto& tag : chen::StringUtil::Split(tags, ',')) {
        auto value = chen::StringUtil::Trim(tag);
        if (!value.empty()) {
            out.push_back(value);
        }
    }
    return out;
}

MediaService::Code MediaService::ListFolders(std::vector<Folder>& out)
{
    out.clear();
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    std::vector<DB::MediaFolderInfo::ptr> folders;
    if (!MediaFolderRepository::List(folders, db)) {
        return Code::DbError;
    }
    for (const auto& folder : folders) {
        Folder item;
        item.id = folder->getId();
        item.name = folder->getName();
        item.path = folder->getPath();
        item.parent_id = folder->getParentId();
        item.file_count = MediaFileRepository::CountByFolder(item.id, db);
        item.size = MediaFileRepository::SizeByFolder(item.id, db);
        item.created_at = folder->getCreateTime();
        out.push_back(std::move(item));
    }
    return Code::Ok;
}

MediaService::Code MediaService::List(
    const Filter& filter,
    int64_t offset,
    int64_t size,
    std::vector<Item>& out,
    int64_t& total,
    int64_t& total_size)
{
    out.clear();
    total = 0;
    total_size = 0;
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }

    MediaFileRepository::Filter repo_filter;
    repo_filter.search = filter.search;
    repo_filter.tags = filter.tags;
    repo_filter.type = ParseType(filter.type);
    if (repo_filter.type < 0) {
        return Code::Invalid;
    }
    if (!filter.folder.empty()) {
        DB::MediaFolderInfo::ptr folder;
        if (!MediaFolderRepository::GetByPath(filter.folder, folder, db)) {
            return Code::Ok;
        }
        repo_filter.folder_id = folder->getId();
    }

    std::vector<DB::MediaFileInfo::ptr> files;
    if (!MediaFileRepository::List(repo_filter, offset, size, files, total, db)) {
        return Code::DbError;
    }
    if (!MediaFileRepository::SumSize(repo_filter, total_size, db)) {
        return Code::DbError;
    }
    for (const auto& file : files) {
        Item item;
        item.id = file->getId();
        item.name = file->getName();
        item.original_name = file->getOriginalName();
        item.type = file->getType();
        item.mime_type = file->getMimeType();
        item.size = file->getSize();
        item.url = file->getUrl();
        item.thumbnail_url = file->getThumbnailUrl();
        item.width = file->getWidth();
        item.height = file->getHeight();
        item.duration = file->getDuration();
        item.author_id = file->getAuthorId();
        item.folder_id = file->getFolderId();
        item.tags = SplitTags(file->getTags());
        item.alt = file->getAlt();
        item.description = file->getDescription();
        item.created_at = file->getCreateTime();
        item.updated_at = file->getUpdateTime();
        item.downloads = file->getDownloads();
        item.is_public = file->getIsPublic() != 0;

        if (item.author_id > 0) {
            auto author = UserRepository::Get(item.author_id, db);
            if (author) {
                item.author_name = author->getName();
            }
        }
        DB::MediaFolderInfo::ptr folder;
        if (MediaFolderRepository::Get(item.folder_id, folder, db)) {
            item.folder = folder->getPath();
        }
        out.push_back(std::move(item));
    }
    return Code::Ok;
}

MediaService::Code MediaService::Delete(int64_t media_id, int& deleted)
{
    deleted = 0;
    return BatchDelete({media_id}, deleted);
}

MediaService::Code MediaService::BatchDelete(const std::vector<int64_t>& ids, int& deleted)
{
    deleted = 0;
    if (ids.empty()) {
        return Code::Invalid;
    }
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    int rows = MediaFileRepository::SoftDelete(ids, db);
    if (rows < 0) {
        return Code::DbError;
    }
    deleted = rows;
    return rows > 0 ? Code::Ok : Code::NotFound;
}

MediaService::Code MediaService::Update(int64_t media_id, const UpdateInput& input, int& updated)
{
    updated = 0;
    auto db = GetDB();
    if (!db) {
        return Code::DbError;
    }
    DB::MediaFileInfo::ptr file;
    if (!MediaFileRepository::Get(media_id, file, db)) {
        return Code::NotFound;
    }
    if (input.has_name) {
        file->setName(input.name);
    }
    if (input.has_alt) {
        file->setAlt(input.alt);
    }
    if (input.has_description) {
        file->setDescription(input.description);
    }
    if (input.has_tags) {
        file->setTags(chen::StringUtil::Join(input.tags, ","));
    }
    if (input.has_is_public) {
        file->setIsPublic(input.is_public ? 1 : 0);
    }
    if (!MediaFileRepository::Update(file, db)) {
        return Code::DbError;
    }
    updated = 1;
    return Code::Ok;
}

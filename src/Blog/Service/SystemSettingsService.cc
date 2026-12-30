#include "SystemSettingsService.hpp"

#include <memory>

#include <Chen/DB/Redis.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/TimeUtil.hpp>
#include <Chen/Util/TypeUtil.hpp>

#include "../Cache/SystemSettingsStore.hpp"
#include "../Config/AppConfig.hpp"
#include "../Repository/SystemSettingsRepository.hpp"
#include "../Util/Util.hpp"


static const char* kSettingsVersionKey = "settings:version";
/// 校验远端版本的最小间隔（毫秒）
static const uint64_t kVersionCheckIntervalMs = 1000;
/// 更新已写库但 INCR 版本失败时，保留到下一次 get 重试
static bool g_version_bump_pending = false;

int64_t SystemSettingsService::ReadRemoteVersion()
{
    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "get %s", kSettingsVersionKey);
    if (!rpy || rpy->type == REDIS_REPLY_ERROR) {
        return -1;
    }
    if (rpy->type == REDIS_REPLY_NIL) {
        return 0;
    }
    if (rpy->type != REDIS_REPLY_STRING || !rpy->str) {
        return -1;
    }
    return chen::TypeUtil::Atoi(rpy->str);
}

int64_t SystemSettingsService::BumpRemoteVersion()
{
    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "incr %s", kSettingsVersionKey);
    if (!rpy || rpy->type != REDIS_REPLY_INTEGER) {
        return 0;
    }
    return rpy->integer;
}

DB::SystemSettingsInfo::ptr SystemSettingsService::loadFromDb(int64_t remote_version)
{
    auto db = GetDB();
    if (!db) {
        ERROR(LOG_ROOT()) << "Get DB connection fail";
        return nullptr;
    }

    auto info = SystemSettingsRepository::Get(1, db);
    if (!info) {
        // Get 同时会把“无行”和查询失败返回成 nullptr，不能直接拿默认对象兜底：
        // 默认对象一旦写入快照，版本又和远端一致，该 worker 会一直返回假配置。
        // 只在确实缺行时补默认行，然后必须重新读取数据库；失败则保留旧快照并下次重试。
        SystemSettingsRepository::InsertDefaultIfAbsent(db);
        info = SystemSettingsRepository::Get(1, db);
        if (!info) {
            ERROR(LOG_ROOT()) << "SystemSettingsService load settings fail, errno=" << db->getErrno()
                              << " errstr=" << db->getErrStr();
            return nullptr;
        }
    }

    SystemSettingsStoreRegistry::GetInstance()->store(info, remote_version);
    SystemSettingsStoreRegistry::GetInstance()->markChecked(chen::TimeUtil::GetCurrentMs());
    return info;
}

DB::SystemSettingsInfo::ptr SystemSettingsService::get()
{
    auto store = SystemSettingsStoreRegistry::GetInstance();
    {
        const uint64_t now_ms = chen::TimeUtil::GetCurrentMs();
        auto data = store->get();
        if (data && now_ms - store->lastCheckMs() < kVersionCheckIntervalMs) {
            return data;
        }
    }

    std::unique_lock<std::mutex> lock(mutex_);
    const uint64_t now_ms = chen::TimeUtil::GetCurrentMs();
    {
        auto data = store->get();
        if (data && now_ms - store->lastCheckMs() < kVersionCheckIntervalMs) {
            return data;
        }
    }

    if (g_version_bump_pending) {
        const int64_t bumped = BumpRemoteVersion();
        if (bumped > 0) {
            auto data = store->get();
            if (data) {
                store->store(data, bumped);
                store->markChecked(now_ms);
                g_version_bump_pending = false;
                return data;
            }
        }
        store->markChecked(now_ms);
        WARN(LOG_ROOT()) << "SystemSettingsService retry version bump fail";
        return store->get();
    }

    const int64_t remote_version = ReadRemoteVersion();
    {
        auto data = store->get();
        if (data && remote_version == store->version()) {
            store->markChecked(now_ms);
            return data;
        }
    }

    auto loaded = loadFromDb(remote_version);
    if (loaded) {
        return loaded;
    }

    // DB 暂时不可用时不要把已有快照清掉；限频后下一次请求再重试加载。
    store->markChecked(now_ms);
    auto stale = store->get();
    if (stale) {
        WARN(LOG_ROOT()) << "SystemSettingsService refresh fail, keep last snapshot";
    }
    return stale;
}

DB::SystemSettingsInfo::ptr SystemSettingsService::clone()
{
    auto current = get();
    if (!current) {
        return nullptr;
    }
    return std::make_shared<DB::SystemSettingsInfo>(*current);
}

bool SystemSettingsService::update(DB::SystemSettingsInfo::ptr info)
{
    if (!info) {
        return false;
    }

    std::unique_lock<std::mutex> lock(mutex_);
    auto db = GetDB();
    if (!db) {
        ERROR(LOG_ROOT()) << "Get DB connection fail";
        return false;
    }

    const int64_t now_sec = static_cast<int64_t>(chen::TimeUtil::GetCurrentSec());
    info->setId(1);
    // 缓存对象可能来自“默认行插入”路径，created_at 为 0；统一兜底为当前时间
    if (info->getCreatedAt() <= 0) {
        info->setCreatedAt(now_sec);
    }
    if (info->getUpdatedAt() <= 0) {
        info->setUpdatedAt(now_sec);
    }
    if (!SystemSettingsRepository::InsertOrUpdate(info, db)) {
        ERROR(LOG_ROOT()) << "SystemSettingsService update fail, errno=" << db->getErrno()
                          << " errstr=" << db->getErrStr();
        return false;
    }

    const int64_t new_version = BumpRemoteVersion();
    g_version_bump_pending = new_version <= 0;
    if (new_version <= 0) {
        WARN(LOG_ROOT()) << "SystemSettingsService bump version fail, will retry";
    }
    auto store = SystemSettingsStoreRegistry::GetInstance();
    store->store(info, new_version > 0 ? new_version : store->version());
    store->markChecked(chen::TimeUtil::GetCurrentMs());
    return true;
}

void SystemSettingsService::refreshIfStale()
{
    auto store = SystemSettingsStoreRegistry::GetInstance();
    if (chen::TimeUtil::GetCurrentMs() - store->lastCheckMs() < kVersionCheckIntervalMs) {
        return;
    }
    get();
}

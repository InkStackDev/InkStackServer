#include "SessionStore.hpp"

#include <Chen/Config/Config.hpp>
#include <Chen/DB/Redis.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/EncryptorUtil.hpp>
#include <Chen/Util/StringUtil.hpp>
#include <Chen/Util/TimeUtil.hpp>
#include <Chen/Util/TypeUtil.hpp>

#include "../Config/AppConfig.hpp"

// SDK 的 SessionDataMgr 只做进程内缓存，不提供 Redis 持久化；
// 这里用 Redis 保存服务端会话，Cookie 只保存随机 SESSIONID。


/// 会话 key 前缀
static const char* kSessionKeyPrefix = "auth:sess:";
/// 用户会话集合 key 前缀
static const char* kUserSessionKeyPrefix = "auth:uid:";

static std::string SessionKey(const std::string& hash)
{
    return std::string(kSessionKeyPrefix) + hash;
}

static std::string UserSessionKey(int64_t uid)
{
    return std::string(kUserSessionKeyPrefix) + std::to_string(uid);
}

static bool IsRedisCmdFailed(const redisReply* reply)
{
    return !reply || reply->type == REDIS_REPLY_ERROR;
}

static bool IsRedisIntegerReply(const redisReply* reply)
{
    return reply && reply->type == REDIS_REPLY_INTEGER;
}

static bool ParseSessionReply(const redisReply* rpy, SessionInfo& info)
{
    if (!rpy || rpy->type != REDIS_REPLY_ARRAY) {
        return false;
    }
    try {
        for (size_t i = 0; i + 1 < rpy->elements; i += 2) {
            const redisReply* key = rpy->element[i];
            const redisReply* val = rpy->element[i + 1];
            if (!key || !key->str || !val || !val->str) {
                continue;
            }
            std::string field(key->str, key->len);
            std::string value(val->str, val->len);
            if (field == "uid") {
                info.uid = chen::TypeUtil::Atoi(value);
            } else if (field == "ip") {
                info.ip = value;
            } else if (field == "ua") {
                info.user_agent = value;
            } else if (field == "created_at") {
                info.created_at = chen::TypeUtil::Atoi(value);
            } else if (field == "last_seen") {
                info.last_seen = chen::TypeUtil::Atoi(value);
            } else if (field == "expires_at") {
                info.expires_at = chen::TypeUtil::Atoi(value);
            }
        }
    } catch (...) {
        return false;
    }
    return info.uid > 0;
}

std::string SessionStore::HashId(const std::string& session_id)
{
    return chen::EncryptorUtil::SHA256(session_id);
}

std::string SessionStore::Create(
    int64_t uid,
    const std::string& ip,
    const std::string& user_agent,
    int64_t idle_ttl,
    int64_t absolute_ttl)
{
    if (!uid) {
        return "";
    }

    int64_t now = chen::TimeUtil::GetCurrentSec();
    int64_t idle = idle_ttl > 0 ? idle_ttl : 24 * 3600;
    int64_t expires_at = now + idle;
    if (absolute_ttl > 0 && expires_at > now + absolute_ttl) {
        expires_at = now + absolute_ttl;
    }

    std::string random;
    try {
        random = chen::EncryptorUtil::GenerateRandomKey(32);
    } catch (...) {
        ERROR(LOG_ROOT()) << "generate session random failed";
        return "";
    }
    std::string session_id = chen::StringUtil::HexEncode(random, false);
    if (session_id.empty()) {
        ERROR(LOG_ROOT()) << "generate session id failed";
        return "";
    }

    std::string hash = HashId(session_id);
    std::string key = SessionKey(hash);
    std::string user_key = UserSessionKey(uid);

    auto rpy = chen::RedisUtil::Cmd(
        GetRedisPoolName(), "hmset %s uid %lld ip %s ua %s created_at %lld last_seen %lld expires_at %lld", key.c_str(),
        uid, ip.c_str(), user_agent.c_str(), now, now, expires_at);
    if (IsRedisCmdFailed(rpy.get())) {
        ERROR(LOG_ROOT()) << "create session failed uid=" << uid;
        return "";
    }

    int64_t ttl = expires_at - now;
    rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "expire %s %lld", key.c_str(), ttl);
    if (!IsRedisIntegerReply(rpy.get()) || rpy->integer != 1) {
        ERROR(LOG_ROOT()) << "set session expire failed uid=" << uid;
        DestroyByHash(hash, uid);
        return "";
    }
    rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "zadd %s %lld %s", user_key.c_str(), expires_at, hash.c_str());
    if (!IsRedisIntegerReply(rpy.get())) {
        ERROR(LOG_ROOT()) << "add session index failed uid=" << uid;
        DestroyByHash(hash, uid);
        return "";
    }
    rpy = chen::RedisUtil::Cmd(
        GetRedisPoolName(), "expire %s %lld", user_key.c_str(), (absolute_ttl > 0 ? absolute_ttl : idle));
    if (!IsRedisIntegerReply(rpy.get()) || rpy->integer != 1) {
        ERROR(LOG_ROOT()) << "set session index expire failed uid=" << uid;
        DestroyByHash(hash, uid);
        return "";
    }

    return session_id;
}

bool SessionStore::Get(const std::string& session_id, SessionInfo& info)
{
    if (session_id.empty()) {
        return false;
    }

    std::string hash = HashId(session_id);
    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "hgetall %s", SessionKey(hash).c_str());
    if (IsRedisCmdFailed(rpy.get())) {
        ERROR(LOG_ROOT()) << "get session failed";
        return false;
    }
    if (rpy->type != REDIS_REPLY_ARRAY || rpy->elements == 0) {
        return false;
    }

    info = SessionInfo();
    info.id = hash;
    if (!ParseSessionReply(rpy.get(), info)) {
        return false;
    }

    int64_t now = chen::TimeUtil::GetCurrentSec();
    if (info.expires_at > 0 && info.expires_at <= now) {
        DestroyByHash(hash, info.uid);
        return false;
    }
    return true;
}

bool SessionStore::Touch(const std::string& session_id, const SessionInfo& info, int64_t idle_ttl, int64_t absolute_ttl)
{
    if (session_id.empty() || !info.uid) {
        return false;
    }

    int64_t now = chen::TimeUtil::GetCurrentSec();
    int64_t idle = idle_ttl > 0 ? idle_ttl : 24 * 3600;
    int64_t expires_at = now + idle;
    if (absolute_ttl > 0 && info.created_at > 0 && expires_at > info.created_at + absolute_ttl) {
        expires_at = info.created_at + absolute_ttl;
    }
    if (expires_at <= now) {
        DestroyByHash(info.id, info.uid);
        return false;
    }

    std::string hash = info.id.empty() ? HashId(session_id) : info.id;
    std::string key = SessionKey(hash);
    std::string user_key = UserSessionKey(info.uid);
    int64_t ttl = expires_at - now;

    auto rpy = chen::RedisUtil::Cmd(
        GetRedisPoolName(), "hmset %s last_seen %lld expires_at %lld", key.c_str(), now, expires_at);
    if (IsRedisCmdFailed(rpy.get())) {
        ERROR(LOG_ROOT()) << "touch session failed uid=" << info.uid;
        DestroyByHash(hash, info.uid);
        return false;
    }
    rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "expire %s %lld", key.c_str(), ttl);
    if (!IsRedisIntegerReply(rpy.get()) || rpy->integer != 1) {
        ERROR(LOG_ROOT()) << "refresh session expire failed uid=" << info.uid;
        DestroyByHash(hash, info.uid);
        return false;
    }
    rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "zadd %s %lld %s", user_key.c_str(), expires_at, hash.c_str());
    if (!IsRedisIntegerReply(rpy.get())) {
        ERROR(LOG_ROOT()) << "refresh session index failed uid=" << info.uid;
        DestroyByHash(hash, info.uid);
        return false;
    }
    rpy = chen::RedisUtil::Cmd(
        GetRedisPoolName(), "expire %s %lld", user_key.c_str(), (absolute_ttl > 0 ? absolute_ttl : idle));
    if (!IsRedisIntegerReply(rpy.get()) || rpy->integer != 1) {
        ERROR(LOG_ROOT()) << "refresh session index expire failed uid=" << info.uid;
        DestroyByHash(hash, info.uid);
        return false;
    }
    return true;
}

void SessionStore::Destroy(const std::string& session_id)
{
    if (session_id.empty()) {
        return;
    }

    std::string hash = HashId(session_id);
    SessionInfo info;
    if (Get(session_id, info)) {
        DestroyByHash(hash, info.uid);
        return;
    }
    chen::RedisUtil::Cmd(GetRedisPoolName(), "del %s", SessionKey(hash).c_str());
}

void SessionStore::DestroyByHash(const std::string& hash, int64_t uid)
{
    if (hash.empty()) {
        return;
    }

    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "del %s", SessionKey(hash).c_str());
    if (IsRedisCmdFailed(rpy.get())) {
        ERROR(LOG_ROOT()) << "delete session failed";
    }
    if (uid > 0) {
        rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "zrem %s %s", UserSessionKey(uid).c_str(), hash.c_str());
        if (IsRedisCmdFailed(rpy.get())) {
            ERROR(LOG_ROOT()) << "remove session index failed uid=" << uid;
        }
    }
}

void SessionStore::DestroyAll(int64_t uid)
{
    if (!uid) {
        return;
    }

    std::string user_key = UserSessionKey(uid);
    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "zrange %s 0 -1", user_key.c_str());
    if (rpy && rpy->type == REDIS_REPLY_ARRAY) {
        for (size_t i = 0; i < rpy->elements; ++i) {
            const redisReply* item = rpy->element[i];
            if (!item || !item->str) {
                continue;
            }
            std::string hash(item->str, item->len);
            auto del_rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "del %s", SessionKey(hash).c_str());
            if (IsRedisCmdFailed(del_rpy.get())) {
                ERROR(LOG_ROOT()) << "delete user session failed uid=" << uid;
            }
        }
    }
    auto del_rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "del %s", user_key.c_str());
    if (IsRedisCmdFailed(del_rpy.get())) {
        ERROR(LOG_ROOT()) << "delete user session index failed uid=" << uid;
    }
}

bool SessionStore::DestroyForUser(int64_t uid, const std::string& hash)
{
    if (!uid || hash.empty()) {
        return false;
    }

    std::string user_key = UserSessionKey(uid);
    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "zscore %s %s", user_key.c_str(), hash.c_str());
    if (IsRedisCmdFailed(rpy.get())) {
        ERROR(LOG_ROOT()) << "query user session failed uid=" << uid;
        return false;
    }
    if (rpy->type != REDIS_REPLY_STRING) {
        return false;
    }

    auto del_rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "del %s", SessionKey(hash).c_str());
    auto zrem_rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "zrem %s %s", user_key.c_str(), hash.c_str());
    if (!IsRedisIntegerReply(del_rpy.get()) || !IsRedisIntegerReply(zrem_rpy.get())) {
        ERROR(LOG_ROOT()) << "destroy user session failed uid=" << uid;
        return false;
    }
    return true;
}

void SessionStore::List(int64_t uid, std::vector<SessionInfo>& sessions)
{
    sessions.clear();
    if (!uid) {
        return;
    }

    std::string user_key = UserSessionKey(uid);
    int64_t now = chen::TimeUtil::GetCurrentSec();
    chen::RedisUtil::Cmd(GetRedisPoolName(), "zremrangebyscore %s 0 %lld", user_key.c_str(), now);

    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "zrange %s 0 -1", user_key.c_str());
    if (!rpy || rpy->type != REDIS_REPLY_ARRAY) {
        return;
    }

    for (size_t i = 0; i < rpy->elements; ++i) {
        const redisReply* item = rpy->element[i];
        if (!item || !item->str) {
            continue;
        }
        std::string hash(item->str, item->len);
        auto detail = chen::RedisUtil::Cmd(GetRedisPoolName(), "hgetall %s", SessionKey(hash).c_str());
        if (IsRedisCmdFailed(detail.get()) || detail->type != REDIS_REPLY_ARRAY) {
            ERROR(LOG_ROOT()) << "load user session detail failed uid=" << uid;
            continue;
        }
        if (detail->elements == 0) {
            auto zrem_rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), "zrem %s %s", user_key.c_str(), hash.c_str());
            if (IsRedisCmdFailed(zrem_rpy.get())) {
                ERROR(LOG_ROOT()) << "remove stale session index failed uid=" << uid;
            }
            continue;
        }
        SessionInfo info;
        info.id = hash;
        if (ParseSessionReply(detail.get(), info) && info.expires_at > now) {
            sessions.push_back(info);
        }
    }
}

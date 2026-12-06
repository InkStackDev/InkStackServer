#include "MetricsService.hpp"

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Chen/DB/Redis.hpp>
#include <Chen/Fiber/Fiber.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/JsonUtil.hpp>
#include <Chen/Util/TimeUtil.hpp>

#include <unistd.h>

#include "../Config/AppConfig.hpp"
#include "../Message/MessagePush.hpp"
#include "../Util/Util.hpp"

static chen::Logger::ptr logger = LOG_ROOT();

/**
 * @brief 路由指标注册表：key 为 `route` + `method`
 * @details 指标对象由 registry 持有、生命周期与进程一致，这里只缓存指针，
 *          避免每条请求都走 registry 的加锁查找。
 */
std::mutex s_mutex;
std::unordered_map<std::string, RouteMetrics> s_routes;
std::vector<chen::http::HttpServer::ptr> s_http_servers;
uint64_t s_start_ms = 0;
bool s_inited = false;
std::atomic<int64_t> s_last_publish_sec{0};
chen::metrics::Counter* s_ws_connect_total = nullptr;
chen::metrics::Counter* s_ws_disconnect_total = nullptr;
chen::metrics::Counter* s_http_rx_bytes = nullptr;
chen::metrics::Counter* s_http_tx_bytes = nullptr;
std::map<std::string, chen::metrics::Counter*> s_ws_connect_fail;

/// 路由指标 key：路径与方法用不可见分隔符拼接，避免与真实路径冲突
static std::string RouteKey(const std::string& route, const std::string& method)
{
    std::string key = route;
    key += '\x1f';
    key += method;
    return key;
}

void Init(
    const std::string& name,
    const std::string& version,
    const std::vector<chen::http::HttpServer::ptr>& http_servers)
{
    std::lock_guard lock(s_mutex);
    if (s_inited) {
        return;
    }
    s_inited = true;
    s_start_ms = chen::TimeUtil::GetCurrentMs();
    s_http_servers = http_servers;

    auto* registry = chen::metrics::RegistryMgr::GetInstance();
    if (!registry) {
        return;
    }

    chen::metrics::Labels labels = {{"name", name}, {"version", version}, {"pid", std::to_string(getpid())}};

    auto info = registry->getGauge("blog_info", "Blog service information", labels);
    if (info) {
        info->set(1);
    }

    registry->getGaugeFunc("blog_process_uptime_seconds", "Blog process uptime in seconds", {}, []() -> int64_t {
        return static_cast<int64_t>((chen::TimeUtil::GetCurrentMs() - s_start_ms) / 1000);
    });

    registry->getGaugeFunc(
        "blog_process_resident_memory_kb", "Blog process resident memory in KB", {}, []() -> int64_t {
            return GetProcessMemoryInfo().rss_kb;
        });

    registry->getGaugeFunc("blog_process_virtual_memory_kb", "Blog process virtual memory in KB", {}, []() -> int64_t {
        return GetProcessMemoryInfo().vm_kb;
    });

    registry->getGaugeFunc("blog_process_threads", "Blog process thread count", {}, []() -> int64_t {
        return GetProcessMemoryInfo().threads;
    });

    registry->getGaugeFunc("blog_system_memory_total_kb", "System total memory in KB", {}, []() -> int64_t {
        return GetSystemMemoryInfo().total_kb;
    });

    registry->getGaugeFunc("blog_system_memory_available_kb", "System available memory in KB", {}, []() -> int64_t {
        return GetSystemMemoryInfo().available_kb;
    });

    registry->getGaugeFunc("blog_fibers", "Current fiber count", {}, []() -> int64_t {
        return chen::Fiber::TotalFibers();
    });

    s_http_rx_bytes =
        registry->getCounter("blog_http_network_receive_bytes_total", "Blog HTTP application receive bytes total", {});
    s_http_tx_bytes = registry->getCounter(
        "blog_http_network_transmit_bytes_total", "Blog HTTP application transmit bytes total", {});

    registry->getGaugeFunc("blog_http_active_connections", "Active HTTP connections", {}, []() -> int64_t {
        int64_t total = 0;
        for (const auto& server : s_http_servers) {
            if (server) {
                total += server->getActiveClientCount();
            }
        }
        return total;
    });

    registry->getGaugeFunc("blog_ws_active_connections", "Active WebSocket connections", {}, []() -> int64_t {
        return OnlineDeviceCount();
    });

    registry->getGaugeFunc("blog_ws_online_devices", "Online WebSocket devices", {}, []() -> int64_t {
        return OnlineDeviceCount();
    });

    registry->getGaugeFunc("blog_online_users", "Online users (deduplicated)", {}, []() -> int64_t {
        return OnlineUserCount();
    });

    registry->getGaugeFunc(
        "blog_metrics_snapshot_age_seconds", "Seconds since last metrics snapshot publish", {}, []() -> int64_t {
            int64_t last = s_last_publish_sec.load(std::memory_order_relaxed);
            if (last <= 0) {
                return -1;
            }
            return static_cast<int64_t>(chen::TimeUtil::GetCurrentSec()) - last;
        });

    s_ws_connect_total = registry->getCounter("blog_ws_connect_total", "WebSocket handshake attempts", {});
    s_ws_disconnect_total = registry->getCounter("blog_ws_disconnect_total", "WebSocket disconnects", {});
    for (const char* reason : {"no_cookie", "not_logged_in", "invalid_session", "internal"}) {
        s_ws_connect_fail[reason] =
            registry->getCounter("blog_ws_connect_fail_total", "WebSocket handshake failures", {{"reason", reason}});
    }
}

RouteMetrics GetRouteMetrics(const std::string& route, const std::string& method)
{
    if (route.empty()) {
        return {};
    }

    const std::string key = RouteKey(route, method);

    std::lock_guard lock(s_mutex);
    auto it = s_routes.find(key);
    if (it != s_routes.end()) {
        return it->second;
    }

    auto* registry = chen::metrics::RegistryMgr::GetInstance();
    if (!registry) {
        return {};
    }

    const chen::metrics::Labels labels = {{"route", route}, {"method", method}};

    RouteMetrics metrics;
    metrics.requests = registry->getCounter("blog_http_requests_total", "Blog HTTP requests total", labels);
    metrics.errors = registry->getCounter("blog_http_errors_total", "Blog HTTP error responses total", labels);
    metrics.duration =
        registry->getHistogram("blog_http_request_duration_seconds", "Blog HTTP request duration in seconds", labels);

    s_routes.emplace(key, metrics);
    return metrics;
}

void RecordRequest(
    const RouteMetrics& route_metrics,
    uint64_t used_us,
    int32_t err,
    uint64_t rx_bytes,
    uint64_t tx_bytes)
{
    if (s_http_rx_bytes && rx_bytes > 0) {
        s_http_rx_bytes->inc(rx_bytes);
    }
    if (s_http_tx_bytes && tx_bytes > 0) {
        s_http_tx_bytes->inc(tx_bytes);
    }
    if (route_metrics.requests) {
        route_metrics.requests->inc();
    }
    if (err != 0 && route_metrics.errors) {
        route_metrics.errors->inc();
    }
    if (route_metrics.duration) {
        route_metrics.duration->observe(static_cast<double>(used_us) / 1000000.0);
    }
}

/// 快照 TTL：实例异常退出后最多 60s 从聚合里消失
constexpr int kSnapshotTtlSec = 60;
static const char* kSnapshotIndexKey = "metrics:instances";
static const char* kSnapshotPrefix = "metrics:inst:";

static std::atomic<int64_t> s_last_degraded_warn_sec{0};

static std::string SnapshotKey()
{
    return std::string(kSnapshotPrefix) + std::to_string(GetServerInstanceId()) + ":" + std::to_string(getpid());
}

/**
 * @brief 是否为路由级指标（labels 里带 route）
 */
static bool IsRouteScoped(const Json::Value& item)
{
    return item.isMember("labels") && item["labels"].isObject() && item["labels"].isMember("route");
}

/**
 * @brief 路由级指标的空值裁剪
 * @details 路由在注册时就建好 series，但绝大多数接口在任意时刻都是 0 流量。
 *          直接跳过零值可以把快照体积压到“有流量的路由数”量级；
 *          聚合侧缺失即视作 0，语义不变。
 */
static bool IsEmptyRouteMetric(const Json::Value& item)
{
    if (!IsRouteScoped(item)) {
        return false;
    }
    if (item.isMember("count")) {
        return item["count"].asUInt64() == 0;
    }
    if (item.isMember("value")) {
        return item["value"].asInt64() == 0;
    }
    return false;
}

/**
 * @brief 渲染本进程快照并裁剪零值路由指标
 */
static bool BuildSnapshot(Json::Value& out)
{
    auto* registry = chen::metrics::RegistryMgr::GetInstance();
    if (!registry) {
        return false;
    }
    if (!chen::JsonUtil::FromString(out, registry->RenderJson())) {
        return false;
    }
    if (!out.isMember("metrics") || !out["metrics"].isArray()) {
        return false;
    }

    Json::Value filtered(Json::arrayValue);
    for (const auto& item : out["metrics"]) {
        if (!item.isObject() || IsEmptyRouteMetric(item)) {
            continue;
        }
        filtered.append(item);
    }
    out["metrics"] = std::move(filtered);
    return true;
}

static std::string LabelsKey(const Json::Value& labels)
{
    std::string key;
    if (!labels.isObject()) {
        return key;
    }
    for (Json::ValueConstIterator it = labels.begin(); it != labels.end(); ++it) {
        key += it.name();
        key += '=';
        key += it->asString();
        key += '\x1f';
    }
    return key;
}

enum class MetricsServiceMergeMode {
    Sum,
    Max,
    Min,
    First
};

static MetricsServiceMergeMode ModeFor(const std::string& name)
{
    if (name == "blog_info") {
        return MetricsServiceMergeMode::First;
    }
    if (name == "blog_online_users" || name == "blog_ws_active_connections" || name == "blog_ws_online_devices"
        || name.rfind("blog_system_memory_", 0) == 0 || name == "blog_metrics_snapshot_age_seconds") {
        return MetricsServiceMergeMode::Max;
    }
    if (name == "blog_process_uptime_seconds") {
        return MetricsServiceMergeMode::Min;
    }
    return MetricsServiceMergeMode::Sum;
}

static void MergeItem(std::map<std::string, Json::Value>& merged, const Json::Value& item)
{
    const std::string name = item["name"].asString();
    std::string key = name;
    key += '\x1f';
    key += LabelsKey(item["labels"]);

    auto it = merged.find(key);
    if (it == merged.end()) {
        merged.emplace(key, item);
        return;
    }

    MetricsServiceMergeMode mode = ModeFor(name);
    if (mode == MetricsServiceMergeMode::First) {
        return;
    }

    Json::Value& dst = it->second;

    if (dst.isMember("buckets") && dst["buckets"].isArray()) {
        for (const auto& src_bucket : item["buckets"]) {
            bool found = false;
            for (auto& bucket : dst["buckets"]) {
                if (bucket.isMember("le") && src_bucket.isMember("le")
                    && bucket["le"].asDouble() == src_bucket["le"].asDouble()) {
                    bucket["cumulative"] =
                        Json::Value::UInt64(bucket["cumulative"].asUInt64() + src_bucket["cumulative"].asUInt64());
                    found = true;
                    break;
                }
            }
            if (!found) {
                dst["buckets"].append(src_bucket);
            }
        }
        const Json::UInt64 count = dst["count"].asUInt64() + item["count"].asUInt64();
        dst["count"] = Json::Value::UInt64(count);
        dst["sum"] = dst["sum"].asDouble() + item["sum"].asDouble();
        return;
    }

    const int64_t lhs = dst.isMember("value") ? dst["value"].asInt64() : 0;
    const int64_t rhs = item.isMember("value") ? item["value"].asInt64() : 0;
    int64_t value = lhs + rhs;
    if (mode == MetricsServiceMergeMode::Max) {
        value = std::max(lhs, rhs);
    } else if (mode == MetricsServiceMergeMode::Min) {
        value = std::min(lhs, rhs);
    }
    dst["value"] = Json::Value::Int64(value);
}

void PublishSnapshot()
{
    Json::Value snapshot;
    if (!BuildSnapshot(snapshot)) {
        return;
    }

    const std::string key = SnapshotKey();
    const std::string ttl = std::to_string(kSnapshotTtlSec);
    const std::string now = std::to_string(chen::TimeUtil::GetCurrentSec());
    const std::string cleanup_before = std::to_string(chen::TimeUtil::GetCurrentSec() - kSnapshotTtlSec * 2);

    using RedisArgs = std::vector<std::string>;
    auto rpy =
        chen::RedisUtil::Cmd(GetRedisPoolName(), RedisArgs{"setex", key, ttl, chen::JsonUtil::ToString(snapshot)});
    if (rpy) {
        s_last_publish_sec.store(chen::TimeUtil::GetCurrentSec(), std::memory_order_relaxed);
    }
    chen::RedisUtil::Cmd(GetRedisPoolName(), RedisArgs{"zadd", kSnapshotIndexKey, now, key});
    chen::RedisUtil::Cmd(GetRedisPoolName(), RedisArgs{"zremrangebyscore", kSnapshotIndexKey, "-inf", cleanup_before});
}

struct MetricsSnapshotEntry {
    std::string key;
    Json::Value value;
};

/**
 * @brief 读取本进程与其它存活实例的快照
 */
static bool LoadMetricSnapshots(std::vector<MetricsSnapshotEntry>& snapshots, bool& degraded)
{
    auto* registry = chen::metrics::RegistryMgr::GetInstance();
    if (!registry) {
        return false;
    }

    Json::Value own;
    if (!BuildSnapshot(own)) {
        return false;
    }
    snapshots.push_back({SnapshotKey(), std::move(own)});

    degraded = false;
    const std::string min_score = std::to_string(chen::TimeUtil::GetCurrentSec() - kSnapshotTtlSec);
    using RedisArgs = std::vector<std::string>;
    auto index =
        chen::RedisUtil::Cmd(GetRedisPoolName(), RedisArgs{"zrangebyscore", kSnapshotIndexKey, min_score, "+inf"});
    if (!index || index->type != REDIS_REPLY_ARRAY) {
        degraded = true;
        int64_t now = chen::TimeUtil::GetCurrentSec();
        int64_t last_warn = s_last_degraded_warn_sec.load(std::memory_order_relaxed);
        if (now - last_warn >= 60) {
            s_last_degraded_warn_sec.store(now, std::memory_order_relaxed);
            WARN(logger) << "metrics aggregation degraded: redis snapshot index unavailable";
        }
    }
    if (index && index->type == REDIS_REPLY_ARRAY) {
        const std::string own_key = SnapshotKey();
        for (size_t i = 0; i < index->elements; ++i) {
            const auto* element = index->element[i];
            if (!element || !element->str) {
                continue;
            }
            std::string key(element->str, element->len);
            if (key == own_key) {
                continue;
            }
            auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), RedisArgs{"get", key});
            if (!rpy || rpy->type != REDIS_REPLY_STRING) {
                continue;
            }
            Json::Value value;
            if (!chen::JsonUtil::FromString(value, std::string(rpy->str, rpy->len))) {
                continue;
            }
            snapshots.push_back({std::move(key), std::move(value)});
        }
    }

    std::sort(snapshots.begin(), snapshots.end(), [](const MetricsSnapshotEntry& lhs, const MetricsSnapshotEntry& rhs) {
        return lhs.key < rhs.key;
    });
    return true;
}

/**
 * @brief 从快照 key `metrics:inst:<instance>:<pid>` 拆出实例号与 PID
 */
static void ParseSnapshotKey(const std::string& key, std::string& instance_id, std::string& pid)
{
    const std::string prefix = kSnapshotPrefix;
    std::string rest = key.rfind(prefix, 0) == 0 ? key.substr(prefix.size()) : key;
    const size_t pos = rest.rfind(':');
    if (pos == std::string::npos) {
        instance_id = rest;
        pid = "-";
        return;
    }
    instance_id = rest.substr(0, pos);
    pid = rest.substr(pos + 1);
}

static bool HasMetric(const Json::Value& metrics, const std::string& name)
{
    for (const auto& item : metrics) {
        if (item.isObject() && item["name"].asString() == name) {
            return true;
        }
    }
    return false;
}

/**
 * @brief 读取一个 gauge 的值；同名多条时取最大值
 */
static double MetricGauge(const Json::Value& metrics, const std::string& name, double fallback = 0)
{
    bool found = false;
    double result = fallback;
    for (const auto& item : metrics) {
        if (!item.isObject() || item["name"].asString() != name) {
            continue;
        }
        if (!item.isMember("value")) {
            continue;
        }
        const double value = item["value"].asDouble();
        result = found ? std::max(result, value) : value;
        found = true;
    }
    return result;
}

static double MetricSum(const Json::Value& metrics, const std::string& name, double fallback = 0)
{
    double result = fallback;
    for (const auto& item : metrics) {
        if (item.isObject() && item["name"].asString() == name && item.isMember("value")) {
            result += item["value"].asDouble();
        }
    }
    return result;
}

static std::string MetricLabel(const Json::Value& metrics, const std::string& name, const std::string& label)
{
    for (const auto& item : metrics) {
        if (item.isObject() && item["name"].asString() == name && item["labels"].isObject()) {
            return item["labels"][label].asString();
        }
    }
    return {};
}

struct MetricsHistogram {
    std::map<double, uint64_t> buckets;
    uint64_t count = 0;
    double sum = 0;
};

static void MergeRouteHistograms(const Json::Value& metrics, MetricsHistogram& out)
{
    for (const auto& item : metrics) {
        if (!item.isObject() || item["name"].asString() != "blog_http_request_duration_seconds") {
            continue;
        }
        if (item["buckets"].isArray()) {
            for (const auto& bucket : item["buckets"]) {
                if (!bucket.isMember("le")) {
                    continue;
                }
                out.buckets[bucket["le"].asDouble()] += bucket["cumulative"].asUInt64();
            }
        }
        out.count += item["count"].asUInt64();
        out.sum += item["sum"].asDouble();
    }
}

static double HistogramPercentileMs(const MetricsHistogram& histogram, double ratio)
{
    if (histogram.count == 0 || histogram.buckets.empty()) {
        return 0;
    }
    const double target = static_cast<double>(histogram.count) * ratio;
    for (const auto& [le, cumulative] : histogram.buckets) {
        if (static_cast<double>(cumulative) >= target) {
            return le * 1000.0;
        }
    }
    return histogram.buckets.rbegin()->first * 1000.0;
}

static size_t CountUniqueInstances(const std::vector<MetricsSnapshotEntry>& snapshots);

bool CollectClusterMetrics(Json::Value& out)
{
    std::vector<MetricsSnapshotEntry> snapshots;
    bool degraded = false;
    if (!LoadMetricSnapshots(snapshots, degraded)) {
        return false;
    }

    std::map<std::string, Json::Value> merged;
    for (const auto& snapshot : snapshots) {
        if (!snapshot.value.isMember("metrics") || !snapshot.value["metrics"].isArray()) {
            continue;
        }
        for (const auto& item : snapshot.value["metrics"]) {
            MergeItem(merged, item);
        }
    }

    // help 是编译期常量，按指标名去重后单独返回，避免每条 series 重复携带
    Json::Value list(Json::arrayValue);
    Json::Value helps(Json::objectValue);
    for (auto& entry : merged) {
        Json::Value item = std::move(entry.second);
        const std::string name = item["name"].asString();
        if (!helps.isMember(name)) {
            helps[name] = item["help"].asString();
        }
        item.removeMember("help");
        list.append(std::move(item));
    }
    out = Json::Value(Json::objectValue);
    out["metrics"] = std::move(list);
    out["helps"] = std::move(helps);
    out["instance_count"] = CountUniqueInstances(snapshots);
    out["degraded"] = degraded;
    return true;
}

/**
 * @brief 统计逻辑实例数，避免滚动重启时同一实例的新旧进程被重复计数
 */
static size_t CountUniqueInstances(const std::vector<MetricsSnapshotEntry>& snapshots)
{
    std::map<std::string, bool> unique;
    for (const auto& snapshot : snapshots) {
        std::string instance_id;
        std::string pid;
        ParseSnapshotKey(snapshot.key, instance_id, pid);
        unique[instance_id] = true;
    }
    return unique.size();
}

/**
 * @brief 合并同一逻辑实例的新旧进程快照
 * @details 滚动重启期间旧 worker 仍会发布快照，按 uptime 选择新进程作为主记录，
 *          连接数/在线用户取两者最大值，避免瞬时掉零。
 */
static void MergeInstanceSnapshot(Json::Value& dst, const Json::Value& src)
{
    const double dst_uptime = dst["uptime_seconds"].asDouble();
    const double src_uptime = src["uptime_seconds"].asDouble();
    const double dst_age = dst["snapshot_age_seconds"].asDouble();
    const double src_age = src["snapshot_age_seconds"].asDouble();
    const bool src_newer = src_uptime < dst_uptime || (src_uptime == dst_uptime && src_age < dst_age);

    const double http_connections = std::max(dst["http_connections"].asDouble(), src["http_connections"].asDouble());
    const double ws_connections = std::max(dst["ws_connections"].asDouble(), src["ws_connections"].asDouble());
    const double online_users = std::max(dst["online_users"].asDouble(), src["online_users"].asDouble());
    const double snapshot_age = std::max(dst_age, src_age);

    if (src_newer) {
        Json::Value merged = src;
        merged["http_connections"] = http_connections;
        merged["ws_connections"] = ws_connections;
        merged["online_users"] = online_users;
        merged["snapshot_age_seconds"] = snapshot_age;
        dst = std::move(merged);
        return;
    }

    dst["http_connections"] = http_connections;
    dst["ws_connections"] = ws_connections;
    dst["online_users"] = online_users;
    dst["snapshot_age_seconds"] = snapshot_age;
}

bool CollectInstanceMetrics(Json::Value& out)
{
    std::vector<MetricsSnapshotEntry> snapshots;
    bool degraded = false;
    if (!LoadMetricSnapshots(snapshots, degraded)) {
        return false;
    }

    Json::Value instances(Json::arrayValue);
    std::map<std::string, size_t> instance_index;
    for (const auto& snapshot : snapshots) {
        if (!snapshot.value.isMember("metrics") || !snapshot.value["metrics"].isArray()) {
            continue;
        }
        const Json::Value& metrics = snapshot.value["metrics"];
        const bool gateway = HasMetric(metrics, "gateway_info");
        const std::string info = gateway ? "gateway_info" : "blog_info";
        const std::string prefix = gateway ? "gateway_" : "blog_";

        std::string instance_id;
        std::string pid;
        ParseSnapshotKey(snapshot.key, instance_id, pid);

        Json::Value item(Json::objectValue);
        item["instance"] = instance_id;
        item["role"] = gateway ? "gateway" : "blog";
        item["pid"] = MetricLabel(metrics, info, "pid").empty() ? pid : MetricLabel(metrics, info, "pid");
        item["name"] = MetricLabel(metrics, info, "name");
        item["version"] = MetricLabel(metrics, info, "version");
        item["uptime_seconds"] = MetricGauge(metrics, prefix + "process_uptime_seconds");
        item["rss_kb"] = MetricGauge(metrics, prefix + "process_resident_memory_kb");
        item["threads"] = MetricGauge(metrics, prefix + "process_threads");
        item["fibers"] = MetricGauge(metrics, prefix + "fibers");
        item["http_connections"] = gateway ? 0 : MetricGauge(metrics, "blog_http_active_connections");
        item["ws_connections"] = gateway ? MetricGauge(metrics, "gateway_ws_active_connections") : 0;
        item["online_users"] = MetricGauge(metrics, prefix + "online_users");
        item["snapshot_age_seconds"] = MetricGauge(metrics, prefix + "metrics_snapshot_age_seconds");
        item["rx_bytes"] = gateway ? MetricGauge(metrics, "gateway_ws_receive_bytes_total")
                                   : MetricGauge(metrics, "blog_http_network_receive_bytes_total");
        item["tx_bytes"] = gateway ? MetricGauge(metrics, "gateway_ws_transmit_bytes_total")
                                   : MetricGauge(metrics, "blog_http_network_transmit_bytes_total");

        std::string group = item["role"].asString();
        group += '\x1f';
        group += item["instance"].asString();
        if (item["instance"].asString().empty()) {
            group += item["name"].asString();
        }
        auto it = instance_index.find(group);
        if (it == instance_index.end()) {
            instance_index.emplace(group, instances.size());
            instances.append(std::move(item));
        } else {
            MergeInstanceSnapshot(instances[static_cast<Json::ArrayIndex>(it->second)], item);
        }
    }

    out = Json::Value(Json::objectValue);
    out["instances"] = std::move(instances);
    out["degraded"] = degraded;
    return true;
}

static std::mutex s_history_mutex;
static uint64_t s_history_last_requests = 0;
static uint64_t s_history_last_errors = 0;
static uint64_t s_history_last_rx_bytes = 0;
static uint64_t s_history_last_tx_bytes = 0;
static int64_t s_history_last_sec = 0;

void SampleMetricsHistory()
{
    Json::Value cluster;
    if (!CollectClusterMetrics(cluster) || !cluster["metrics"].isArray()) {
        return;
    }
    const Json::Value& metrics = cluster["metrics"];

    const int64_t now = chen::TimeUtil::GetCurrentSec();
    const uint64_t requests = static_cast<uint64_t>(MetricSum(metrics, "blog_http_requests_total"));
    const uint64_t errors = static_cast<uint64_t>(MetricSum(metrics, "blog_http_errors_total"));
    const uint64_t rx_bytes = static_cast<uint64_t>(
        MetricSum(metrics, "blog_http_network_receive_bytes_total")
        + MetricSum(metrics, "gateway_ws_receive_bytes_total"));
    const uint64_t tx_bytes = static_cast<uint64_t>(
        MetricSum(metrics, "blog_http_network_transmit_bytes_total")
        + MetricSum(metrics, "gateway_ws_transmit_bytes_total"));
    const double uptime = MetricGauge(metrics, "blog_process_uptime_seconds");
    const int64_t instance_count = cluster["instance_count"].asInt64();

    MetricsHistogram histogram;
    MergeRouteHistograms(metrics, histogram);

    double qps = 0;
    uint64_t interval_errors = 0;
    uint64_t interval_rx_bytes = 0;
    uint64_t interval_tx_bytes = 0;
    double interval_error_rate = 0;
    {
        std::lock_guard lock(s_history_mutex);
        if (s_history_last_sec > 0 && now > s_history_last_sec && requests >= s_history_last_requests) {
            const uint64_t request_delta = requests - s_history_last_requests;
            interval_errors = errors >= s_history_last_errors ? errors - s_history_last_errors : 0;
            interval_rx_bytes = rx_bytes >= s_history_last_rx_bytes ? rx_bytes - s_history_last_rx_bytes : 0;
            interval_tx_bytes = tx_bytes >= s_history_last_tx_bytes ? tx_bytes - s_history_last_tx_bytes : 0;
            qps = static_cast<double>(request_delta) / static_cast<double>(now - s_history_last_sec);
            interval_error_rate = request_delta > 0
                ? static_cast<double>(interval_errors) / static_cast<double>(request_delta) * 100.0
                : 0.0;
        } else if (uptime > 0) {
            qps = static_cast<double>(requests) / uptime;
        }
        s_history_last_sec = now;
        s_history_last_requests = requests;
        s_history_last_errors = errors;
        s_history_last_rx_bytes = rx_bytes;
        s_history_last_tx_bytes = tx_bytes;
    }

    Json::Value point(Json::objectValue);
    point["ts"] = Json::Value::Int64(now);
    point["qps"] = qps;
    point["errors"] = Json::Value::UInt64(interval_errors);
    point["error_rate"] = interval_error_rate;
    point["rx_bytes"] = Json::Value::UInt64(interval_rx_bytes);
    point["tx_bytes"] = Json::Value::UInt64(interval_tx_bytes);
    point["p95_ms"] = HistogramPercentileMs(histogram, 0.95);
    point["p99_ms"] = HistogramPercentileMs(histogram, 0.99);
    point["http_connections"] = MetricGauge(metrics, "blog_http_active_connections");
    const double gateway_ws = MetricSum(metrics, "gateway_ws_active_connections");
    point["ws_connections"] = gateway_ws > 0 ? gateway_ws : MetricGauge(metrics, "blog_ws_active_connections");
    point["online_users"] = MetricGauge(metrics, "blog_online_users");
    point["instances"] = Json::Value::Int64(instance_count);

    using RedisArgs = std::vector<std::string>;
    const std::string json = chen::JsonUtil::ToString(point);
    chen::RedisUtil::Cmd(GetRedisPoolName(), RedisArgs{"lpush", "metrics:history", json});
    chen::RedisUtil::Cmd(GetRedisPoolName(), RedisArgs{"ltrim", "metrics:history", "0", "1439"});
}

bool CollectMetricsHistory(Json::Value& out)
{
    using RedisArgs = std::vector<std::string>;
    auto rpy = chen::RedisUtil::Cmd(GetRedisPoolName(), RedisArgs{"lrange", "metrics:history", "0", "-1"});
    if (!rpy || rpy->type != REDIS_REPLY_ARRAY) {
        return false;
    }

    Json::Value history(Json::arrayValue);
    for (size_t i = 0; i < rpy->elements; ++i) {
        const auto* element = rpy->element[i];
        if (!element || !element->str) {
            continue;
        }
        Json::Value point;
        if (!chen::JsonUtil::FromString(point, std::string(element->str, element->len))) {
            continue;
        }
        history.append(std::move(point));
    }

    // LPUSH 写入，读取后按时间升序返回，便于前端直接绘图
    Json::Value ordered(Json::arrayValue);
    for (auto it = history.end(); it != history.begin();) {
        --it;
        ordered.append(*it);
    }
    out = Json::Value(Json::objectValue);
    out["history"] = std::move(ordered);
    out["degraded"] = false;
    return true;
}

void RecordWsConnect(bool ok, const std::string& reason)
{
    if (ok) {
        if (s_ws_connect_total) {
            s_ws_connect_total->inc();
        }
        return;
    }

    auto it = s_ws_connect_fail.find(reason);
    if (it == s_ws_connect_fail.end()) {
        it = s_ws_connect_fail.find("internal");
    }
    if (it != s_ws_connect_fail.end() && it->second) {
        it->second->inc();
    }
}

void RecordWsDisconnect()
{
    if (s_ws_disconnect_total) {
        s_ws_disconnect_total->inc();
    }
}

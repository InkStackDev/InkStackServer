#include "GatewayMetrics.hpp"

#include <Chen/Config/Config.hpp>
#include <Chen/DB/Redis.hpp>
#include <Chen/Fiber/Fiber.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Util/JsonUtil.hpp>
#include <Chen/Util/TimeUtil.hpp>

#include <sys/resource.h>
#include <unistd.h>

#include <atomic>
#include <string>
#include <vector>

#include "../Common/RpcConfig.hpp"

extern std::string GatewayRedisName();
extern int64_t GatewayConnectionCount();
extern int64_t GatewayDeviceCount();
extern int64_t GatewayOnlineUserCount();
extern int64_t GatewayWsRxBytes();
extern int64_t GatewayWsTxBytes();

static chen::ConfigVar<std::string>::ptr g_instance_id =
    chen::Config::Lookup("server.instance_id", std::string("1"), "Gateway instance id");

static std::atomic<int64_t> s_last_publish_sec{0};
static int64_t s_start_sec = chen::TimeUtil::GetCurrentSec();

static std::string MetricsInstanceId()
{
    const std::string configured = g_instance_id->getValue();
    if (!configured.empty()) {
        return configured;
    }
    return std::to_string(GetRpcConf().bus_id.instance);
}

static int64_t ResidentMemoryKb()
{
    struct rusage usage = {};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return 0;
    }
    return static_cast<int64_t>(usage.ru_maxrss);
}

void GatewayPublishMetrics()
{
    const int64_t now = chen::TimeUtil::GetCurrentSec();
    const int64_t online_users = GatewayOnlineUserCount();
    const int64_t connections = GatewayConnectionCount();
    const int64_t devices = GatewayDeviceCount();

    Json::Value metrics(Json::arrayValue);
    auto append_gauge = [&metrics](
                            const std::string& name, const std::string& help, double value,
                            const Json::Value& labels = Json::Value(Json::objectValue)) -> void {
        Json::Value item(Json::objectValue);
        item["name"] = name;
        item["help"] = help;
        item["type"] = "gauge";
        item["labels"] = labels;
        item["value"] = value;
        metrics.append(std::move(item));
    };

    Json::Value info_labels(Json::objectValue);
    info_labels["name"] = "Gateway";
    info_labels["version"] = "0.3.0";
    info_labels["pid"] = std::to_string(getpid());

    append_gauge("gateway_info", "Gateway service information", 1, info_labels);
    append_gauge("gateway_process_uptime_seconds", "Gateway process uptime in seconds", now - s_start_sec);
    append_gauge("gateway_process_resident_memory_kb", "Gateway process resident memory in KB", ResidentMemoryKb());
    append_gauge("gateway_fibers", "Current fiber count", static_cast<double>(chen::Fiber::TotalFibers()));
    append_gauge("gateway_ws_active_connections", "Active WS connections", static_cast<double>(connections));
    append_gauge("gateway_ws_online_devices", "Online WS devices", static_cast<double>(devices));
    append_gauge("gateway_online_users", "Online users (deduplicated)", static_cast<double>(online_users));
    append_gauge(
        "gateway_ws_receive_bytes_total", "Gateway WS application receive bytes total",
        static_cast<double>(GatewayWsRxBytes()));
    append_gauge(
        "gateway_ws_transmit_bytes_total", "Gateway WS application transmit bytes total",
        static_cast<double>(GatewayWsTxBytes()));

    const int64_t last_publish = s_last_publish_sec.load(std::memory_order_relaxed);
    const int64_t age = last_publish <= 0 ? 0 : now - last_publish;
    append_gauge("gateway_metrics_snapshot_age_seconds", "Seconds since last metrics snapshot publish", age);

    Json::Value snapshot(Json::objectValue);
    snapshot["metrics"] = std::move(metrics);

    const std::string key = "metrics:inst:" + MetricsInstanceId() + ":" + std::to_string(getpid());
    using RedisArgs = std::vector<std::string>;
    auto rpy =
        chen::RedisUtil::Cmd(GatewayRedisName(), RedisArgs{"setex", key, "60", chen::JsonUtil::ToString(snapshot)});
    if (rpy) {
        s_last_publish_sec.store(now, std::memory_order_relaxed);
    }
    chen::RedisUtil::Cmd(GatewayRedisName(), RedisArgs{"zadd", "metrics:instances", std::to_string(now), key});
    chen::RedisUtil::Cmd(
        GatewayRedisName(), RedisArgs{"zremrangebyscore", "metrics:instances", "-inf", std::to_string(now - 120)});
}

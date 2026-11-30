#include <Chen/Application.hpp>
#include <Chen/IOManager/IOManager.hpp>
#include <Chen/DB/FoxThread.hpp>
#include <Chen/DB/Redis.hpp>
#include <Chen/Http/WSServer.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Module/Module.hpp>
#include <Chen/Timer/Timer.hpp>

#include <string>
#include <vector>

#include "../Common/HubClient.hpp"
#include "GatewayMetrics.hpp"
#include "GatewayPushRpc.hpp"

void InstallGatewayWsServlet(chen::http::WSServer::ptr server);
void GatewayCloseAll(const std::string& message);
void GatewayRefreshPresence();
std::string GatewayRedisName();

static chen::Timer::ptr g_hub_timer;
static chen::Timer::ptr g_presence_timer;
static chen::Timer::ptr g_metrics_timer;

/**
 * @brief 独立 WS 接入模块
 * @details 与 Blog 模块同仓库、同 SDK，但单独构建为 libgateway.so、单独部署。
 *          提供 WS 接入、会话校验、心跳与连接数；私信帧经 Hub RPC 转给 Blog 处理。
 */
class GatewayModule : public chen::Module {
public:
    GatewayModule()
        : Module("Gateway", "0.3.0", "gateway_module")
    {
    }

    bool onLoad() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onLoad";

        chen::FoxThreadMgr::GetInstance()->init();
        chen::FoxThreadMgr::GetInstance()->start();
        chen::RedisMgr::GetInstance()->init();

        auto redis = chen::RedisMgr::GetInstance()->get(GatewayRedisName());
        if (!redis) {
            ERROR(LOG_ROOT()) << "gateway redis pool unavailable: " << GatewayRedisName();
            return false;
        }

        INFO(LOG_ROOT()) << "gateway redis pool ready: " << GatewayRedisName();
        return true;
    }

    bool onUnload() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onUnload";
        if (g_hub_timer) {
            g_hub_timer->cancel();
            g_hub_timer.reset();
        }
        if (g_presence_timer) {
            g_presence_timer->cancel();
            g_presence_timer.reset();
        }
        if (g_metrics_timer) {
            g_metrics_timer->cancel();
            g_metrics_timer.reset();
        }
        HubClient::Shutdown();
        chen::RedisMgr::GetInstance()->freeAll();
        chen::FoxThreadMgr::GetInstance()->stop();
        return true;
    }

    bool onServerReady() override
    {
        std::vector<chen::TcpServer::ptr> all_servers;
        chen::Application::GetInstance()->getAllServers(all_servers);

        int32_t ws_count = 0;
        for (auto& server : all_servers) {
            auto ws = std::dynamic_pointer_cast<chen::http::WSServer>(server);
            if (!ws) {
                continue;
            }
            InstallGatewayWsServlet(ws);

            ++ws_count;
        }

        if (!ws_count) {
            ERROR(LOG_ROOT()) << "GatewayModule: no WS server found";
            return false;
        }

        HubClient::SetConnectedCallback([](const chen::rpc::RpcClient::ptr& client) {
            if (!GatewayPushRpcInit(client)) {
                ERROR(LOG_ROOT()) << "GatewayPushRpcInit failed";
            }
        });
        HubClient::Init();
        INFO(LOG_ROOT()) << "GatewayModule::onServerReady, ws_servers=" << ws_count;
        return true;
    }

    bool onServerUp() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onServerUp";
        auto iom = chen::IOManager::GetThis();
        if (!iom) {
            ERROR(LOG_ROOT()) << "GatewayModule: no IOManager for hub tick";
            return false;
        }
        g_hub_timer = iom->addTimer(
            1000,
            []() {
                HubClient::Tick();
            },
            true);
        g_presence_timer = iom->addTimer(
            30000,
            []() {
                GatewayRefreshPresence();
            },
            true);
        g_metrics_timer = iom->addTimer(
            5000,
            []() {
                GatewayPublishMetrics();
            },
            true);
        GatewayPublishMetrics();
        return true;
    }

    bool onDeactivate() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onDeactivate";
        GatewayCloseAll(R"({"channel":"system","type":"reloading","reason":"gateway_reloading"})");
        return true;
    }
};

extern "C" {

chen::Module* CreateModule()
{
    INFO(LOG_ROOT()) << "GatewayModule::CreateModule";
    return new GatewayModule;
}

void DestroyModule(const chen::Module* module)
{
    INFO(LOG_ROOT()) << "GatewayModule::DestroyModule";
    delete module;
}
}

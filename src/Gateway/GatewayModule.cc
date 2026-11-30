#include <Chen/Application.hpp>
#include <Chen/DB/FoxThread.hpp>
#include <Chen/DB/Redis.hpp>
#include <Chen/Http/WSServer.hpp>
#include <Chen/Log/Log.hpp>
#include <Chen/Module/Module.hpp>

#include <string>
#include <vector>

void InstallGatewayWsServlet(chen::http::WSServer::ptr server);
std::string GatewayRedisName();

/**
 * @brief 独立 WS 接入模块
 * @details 与 Blog 模块同仓库、同 SDK，但单独构建为 libgateway.so、单独部署。
 *          当前只提供 WS 接入、会话校验、心跳与连接数；聊天帧在接入 RPC 后才会启用。
 */
class GatewayModule : public chen::Module {
public:
    GatewayModule()
        : Module("Gateway", "0.2.0", "gateway_module")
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

        INFO(LOG_ROOT()) << "GatewayModule::onServerReady, ws_servers=" << ws_count;
        return true;
    }

    bool onServerUp() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onServerUp";
        return true;
    }

    bool onDeactivate() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onDeactivate";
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

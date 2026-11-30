#include <Chen/Log/Log.hpp>
#include <Chen/Module/Module.hpp>

/**
 * @brief 独立 WS 接入模块
 * @details 与 Blog 模块同仓库、同 SDK，但单独构建为 libgateway.so、单独部署。
 *          当前只提供模块生命周期骨架，后续在这里接入 WS server、连接注册表和 Hub RPC。
 */
class GatewayModule : public chen::Module {
public:
    GatewayModule()
        : Module("Gateway", "0.1.0", "gateway_module")
    {
    }

    bool onLoad() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onLoad";
        return true;
    }

    bool onUnload() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onUnload";
        return true;
    }

    bool onServerReady() override
    {
        INFO(LOG_ROOT()) << "GatewayModule::onServerReady";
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

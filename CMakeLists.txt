cmake_minimum_required(VERSION 3.22)
project(InkStackServer)

include(cmake/common.cmake)
include(cmake/utils.cmake)
include(cmake/dependencies.cmake)

include_directories(.)
include_directories(${PROJECT_SOURCE_DIR}/protocol/include)

# 业务模块：只包含 Blog 业务；公共代码单独编译进两个模块
create_server_module(blog
        ${PROJECT_SOURCE_DIR}/src/Blog
        ${PROJECT_SOURCE_DIR}/bin/module
        ${PROJECT_SOURCE_DIR}/bin
        dbproxy_data
)
target_sources(blog PRIVATE
        ${PROJECT_SOURCE_DIR}/src/Common/HubClient.cc
        ${PROJECT_SOURCE_DIR}/src/Common/RpcConfig.cc
)
# target_sources 是在 create_server_module 之后追加的，需重新覆盖 __FILE__
force_redefine_file_macro_for_sources(blog)

# 独立 WS 接入模块：单独部署、单独配置，不链接业务 Service/Repository
create_server_module(gateway
        ${PROJECT_SOURCE_DIR}/src/Gateway
        ${PROJECT_SOURCE_DIR}/bin/module-gateway
        ${PROJECT_SOURCE_DIR}/bin
        ""
)
# gateway 复用 Common 的 hub 客户端与 RPC 配置；不链接业务 Service/Repository
target_sources(gateway PRIVATE
        ${PROJECT_SOURCE_DIR}/src/Common/HubClient.cc
        ${PROJECT_SOURCE_DIR}/src/Common/RpcConfig.cc
)
force_redefine_file_macro_for_sources(gateway)

set(EXECUTABLE_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/bin)
set(LIBRARY_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/bin/module)

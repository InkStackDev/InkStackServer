cmake_minimum_required(VERSION 3.22)
project(InkStackServer)

include(cmake/common.cmake)
include(cmake/utils.cmake)
include(cmake/dependencies.cmake)

include_directories(.)
include_directories(${PROJECT_SOURCE_DIR}/protocol/include)

# 业务模块（排除 Gateway，避免把 WS 接入层编进 libblog.so）
create_server_module(blog
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/bin/module
    ${PROJECT_SOURCE_DIR}/bin
    dbproxy_data
        "Gateway"
)

# 独立 WS 接入模块：单独部署、单独配置，不链接业务 Service/Repository
create_server_module(gateway
        ${PROJECT_SOURCE_DIR}/src/Gateway
        ${PROJECT_SOURCE_DIR}/bin/module
        ${PROJECT_SOURCE_DIR}/bin
        ""
)
# gateway 复用 hub 客户端与 RPC 配置；不链接业务 Service/Repository
target_sources(gateway PRIVATE
        ${PROJECT_SOURCE_DIR}/src/Client/HubClient.cc
        ${PROJECT_SOURCE_DIR}/src/Config/RpcConfig.cc
)

set(EXECUTABLE_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/bin)
set(LIBRARY_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/bin/module)

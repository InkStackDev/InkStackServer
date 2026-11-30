# InkStack WS 网关业务配置（由 switch-env.sh 渲染）

# 模块目录：部署包为 <root>/module-gateway（所有 Gateway 实例共享）
module:
  path: ${MODULE_PATH}

# 运行目录、pid 文件与实例编号
server:
  work_path: ${WORK_PATH}
  data_path: ${DATA_PATH}
  pid_file: ${PID_FILE}
  process_name: ${PROCESS_NAME}
  instance_id: ${INSTANCE_ID}
  drain_timeout_ms: 3000
  housekeeping_interval_ms: 500
  worker_ready_timeout_ms: 30000
  worker_restart_interval_ms: 2000

# RPC Hub 客户端：网关注册为独立 peer，接收业务进程的推送/关闭请求
rpc:
  enabled: true
  hub_address: ${RPC_HUB_ADDRESS}
  # bus_id = <zone>.<group>.<service>.<instance>，gateway 的 service 段固定为 4
  bus_id: ${RPC_BUS_ID}
  timeout_ms: 3000
  connect_timeout_ms: 1000
  reconnect_interval_ms: 5000
  heartbeat_interval_ms: 30000

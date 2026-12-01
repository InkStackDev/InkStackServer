# InkStack WS 网关进程配置（由 switch-env.sh 渲染）
#
# 网关只监听 WebSocket，不暴露 HTTP API，也不加载业务模块。
# 配置按领域拆分，Config 启动时会加载 conf/ 下所有 .yml：
#   - system.yml  servers / fiber / workers
#   - log.yml     日志输出
#   - db.yml      Redis / fox_thread
#   - TechHaven.yml  work_path / rpc

servers:
  # WebSocket 接入（业务 WS 入口，nginx 将 /ws 转发到这里）
  - address: ["0.0.0.0:${WS_PORT}"]
    keepalive: 1
    timeout: 300000
    name: chen-ws/1.0.0
    accept_worker: accept
    io_worker: io
    process_worker: io
    type: ws

fiber:
  stack_size: 262144

workers:
  io:
    thread_num: 1
  accept:
    thread_num: 1

# InkStack 业务进程配置（由 switch-env.sh / scripts/cluster/render-instance.sh 渲染）
#
# 配置按领域拆分，Config 启动时会加载 conf/ 下所有 .yml：
#   - system.yml  servers / fiber / workers
#   - log.yml     日志输出
#   - db.yml      MySQL / Redis / fox_thread
#
# 本文件只保留进程与接入层配置：
#   - servers       仅 HTTP API；WebSocket 接入已迁到独立 gateway 模块
#   - fiber         协程栈大小
#   - workers       accept / io 工作线程

servers:
  # HTTP API
  - address: ["0.0.0.0:${HTTP_PORT}"]
    keepalive: 1
    timeout: 1000
    name: chen-http/1.0.0
    accept_worker: accept
    io_worker: io
    process_worker: io
    type: http
    negotiateH2: 1
    args:
      accept_qps: 1000      # 每秒最多接受的新连接数
      accept_burst: 2000    # 瞬时突发上限（缺省 = accept_qps）
      max_conn: 10000       # 最大并发连接数

fiber:
  stack_size: 262144

workers:
  io:
    thread_num: 4
  accept:
    thread_num: 1

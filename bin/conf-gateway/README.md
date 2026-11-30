# WS 网关配置（libgateway.so）

网关与业务进程使用同一份 `bin/server` 和 `libchen.so`，但加载 `libgateway.so`、使用独立的
`conf/`，因此端口、pid、日志和 RPC `bus_id` 都不与业务进程冲突。

## 渲染开发配置

```bash
CONF_DIR="$PWD/bin/conf-gateway" \
OUT_CONF_DIR="$PWD/bin/conf-gateway" \
./switch-env.sh dev
```

生成的 `*.yml` 已被 `.gitignore` 忽略。生产环境先将 `prod.env.example` 复制为 `prod.env` 并填写
Redis / Hub 地址，再用同样方式渲染。

## 当前约定

- WS 端口：`WS_PORT=8092`（业务进程只监听 HTTP，不再监听 8091）
- RPC `bus_id`：`1.1.4.1`（service 段 4 表示 Gateway）
- 提供 WS 接入、Redis 会话校验、连接去重、presence（`ws:user:*` / `ws:device:*` / `ws:online:users`）与心跳
- `send` / `read` 帧通过 Hub RPC 300/301 转给 Blog；通知/私信/踢人由 Blog 通过 310–313 广播到全部 Gateway，
  由本地连接表投递，多实例只做扇出、不做定向 owner 路由
- 网关不加载 MySQL，不 include 业务 `Service` / `Repository`
- 日志文件：`gateway.log`、`gateway-system.log`

## 部署

将 `bin/server`、`bin/module/libgateway.so`、`libchen.so` 与渲染后的 `conf/` 放到同一部署目录，
`server.work_path` 指向该部署根目录（`conf/` 的上一级）启动。具体 systemd / nginx 配置在接入 WS 业务时补齐。

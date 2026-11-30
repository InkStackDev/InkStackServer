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

- WS 端口：独立部署默认 `WS_PORT=8092`；集群包中按实例为 `gateway_N` 分配 8091、8191…
- RPC `bus_id`：`1.1.4.<N>`（service 段 4 表示 Gateway，末段与实例编号一致）
- 提供 WS 接入、Redis 会话校验、连接去重、presence（`ws:user:*` / `ws:device:*` / `ws:online:users`）与心跳
- 每个 Gateway 在 Redis 维护 `ws:gateway:<peer_id>`（TTL 120s）和 `ws:owner:<uid>`（持有该用户连接的 Gateway
  peer 集合）；Blog 的 `MessagePush` 优先按 owner 发 Hub DIRECT，owner 过期时回退广播
- `send` / `read` 帧通过 Hub RPC 300/301 转给 Blog；通知/私信/踢人由 Blog 通过 310–313 下发
- 网关不加载 MySQL，不 include 业务 `Service` / `Repository`
- 日志文件：`gateway.log`、`gateway-system.log`

## 部署

将 `bin/server`、`bin/module/libgateway.so`、`libchen.so` 与渲染后的 `conf/` 放到同一部署目录，
`server.work_path` 指向该部署根目录（`conf/` 的上一级）启动。`module.path` 指向只包含 `libgateway.so`
的模块目录（集群包为 `gateway_N/module`），否则会同时加载 Blog 模块。

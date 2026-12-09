# InkStack 数据与缓存配置（由 switch-env.sh / scripts/cluster/render-instance.sh 渲染）
#
# Config 启动时会加载 conf/ 下所有 .yml，本文件负责：
#   - mysql       业务库
#   - fox_thread  异步 Redis 依赖的线程池
#   - redis       Redis 连接池（会话 / 缓存 / WS 路由 / 分布式租约）

mysql:
  dbs:
    techhaven:
      dbname: ${MYSQL_DBNAME}
      host: ${MYSQL_HOST}
      port: ${MYSQL_PORT}
      user: ${MYSQL_USER}
      passwd: ${MYSQL_PASSWD}
      pool: 10              # 单实例连接数；多实例部署时按 实例数 × pool 估算 max_connections

# 异步 Redis 依赖的线程池（名字固定为 redis，只读取 num / advance）
fox_thread:
  redis:
    num: 2
    advance: 0

redis:
  name: ${REDIS_DBNAME}
  config:
    ${REDIS_DBNAME}:
      host: ${REDIS_HOST}
      type: fox_redis
      pool: 4
      timeout: 3000

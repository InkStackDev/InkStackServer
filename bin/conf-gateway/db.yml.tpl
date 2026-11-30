# InkStack WS 网关数据与缓存配置（由 switch-env.sh 渲染）
#
# 网关只需要 Redis：会话校验、presence、跨实例路由都由 Redis 承担。
# 不配置 mysql，网关不直接访问业务库。

fox_thread:
  redis:
    num: 1
    advance: 0

redis:
  name: ${REDIS_DBNAME}
  config:
    ${REDIS_DBNAME}:
      host: ${REDIS_HOST}
      type: fox_redis
      pool: 4
      timeout: 1000

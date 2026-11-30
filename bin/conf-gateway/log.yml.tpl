# InkStack WS 网关日志配置（由 switch-env.sh 渲染）
#
# 与业务进程共用日志目录时通过文件名区分，避免 root.log 互相覆盖。

logs:
  - name: root
    level: ${LOG_LEVEL}
    appenders:
      - type: FileLogAppender
        file: ${LOG_DIR}/gateway.log
        time_rotate: day
        retention_days: 14
      - type: StdoutLogAppender
  - name: system
    level: info
    appenders:
      - type: FileLogAppender
        file: ${LOG_DIR}/gateway-system.log
        time_rotate: day
        retention_days: 14
      - type: StdoutLogAppender

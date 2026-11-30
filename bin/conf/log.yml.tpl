# InkStack 日志配置（由 switch-env.sh / scripts/cluster/render-instance.sh 渲染）
#
# Config 启动时会加载 conf/ 下所有 .yml，本文件只负责日志 appender。

logs:
  - name: root
    level: ${LOG_LEVEL}
    appenders:
      - type: FileLogAppender
        file: ${LOG_DIR}/root.log
        time_rotate: day
        retention_days: 14
      - type: StdoutLogAppender
  - name: system
    level: info
    appenders:
      - type: FileLogAppender
        file: ${LOG_DIR}/system.log
        time_rotate: day
        retention_days: 14
      - type: StdoutLogAppender
  - name: access
    level: info
    appenders:
      - type: FileLogAppender
        file: ${LOG_DIR}/access.log
        time_rotate: day
        retention_days: 14
      - type: StdoutLogAppender

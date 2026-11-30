#!/usr/bin/env bash
#
# render-gateway.sh — 为单个 Gateway 实例渲染独立配置
#
# 用法:
#   ./scripts/render-gateway.sh --root dist-cluster --name gateway_1 \
#       --instance-id 1 --ws-port 8091 --template-dir bin/conf-gateway
#
# 产物:
#   <root>/<name>/{conf/,instance.env}
#
set -euo pipefail

NAME=""
INSTANCE_ID=""
WS_PORT=""
BUS_ID=""
ROOT="$(pwd)"
TEMPLATE_DIR=""
DEPLOY_PATH=""
LOG_ROOT=""
DATA_PATH=""
ENV_FILE=""
ENV_NAME="prod"

usage() { sed -n '2,18p' "$0"; }

while [ $# -gt 0 ]; do
    case "$1" in
        --name) NAME="${2:-}"; shift 2 ;;
        --instance-id) ARG_INSTANCE_ID="${2:-}"; shift 2 ;;
        --ws-port) ARG_WS_PORT="${2:-}"; shift 2 ;;
        --bus-id) ARG_BUS_ID="${2:-}"; shift 2 ;;
        --root) ROOT="${2:-}"; shift 2 ;;
        --template-dir) TEMPLATE_DIR="${2:-}"; shift 2 ;;
        --deploy-path) DEPLOY_PATH="${2:-}"; shift 2 ;;
        --log-root) LOG_ROOT="${2:-}"; shift 2 ;;
        --data-path) DATA_PATH="${2:-}"; shift 2 ;;
        --env) ENV_NAME="${2:-}"; shift 2 ;;
        --env-file) ENV_FILE="${2:-}"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "未知参数: $1" >&2; exit 2 ;;
    esac
done

ROOT="$(cd "$ROOT" && pwd)"
[ -n "$NAME" ] || { echo "错误: 缺少 --name" >&2; exit 2; }
[ -n "$ARG_INSTANCE_ID" ] || { echo "错误: 缺少 --instance-id" >&2; exit 2; }
[ -n "$TEMPLATE_DIR" ] || TEMPLATE_DIR="$ROOT/conf-gateway"
[ -d "$TEMPLATE_DIR" ] || { echo "错误: 模板目录不存在: $TEMPLATE_DIR" >&2; exit 2; }

if [ -z "$ENV_FILE" ]; then
    ENV_FILE="$TEMPLATE_DIR/$ENV_NAME.env"
fi
[ -f "$ENV_FILE" ] || { echo "错误: 找不到 env 文件 $ENV_FILE" >&2; exit 2; }

DEPLOY_PATH="${DEPLOY_PATH:-/opt/techhaven}"
LOG_ROOT="${LOG_ROOT:-/data/apps}"

set -a
# shellcheck disable=SC1090
. "$ENV_FILE"
set +a

# env 文件里是单实例默认值，必须有命令行参数优先，否则多实例会共用同一个端口/bus_id
INSTANCE_ID="$ARG_INSTANCE_ID"
WS_PORT="${ARG_WS_PORT:-8092}"
BUS_ID="${ARG_BUS_ID:-1.1.4.$INSTANCE_ID}"

export WORK_PATH="$DEPLOY_PATH"
export LOG_DIR="$LOG_ROOT/$NAME/logs"
export PID_FILE="$NAME/gateway.pid"
export DATA_PATH="${DATA_PATH:-${DATA_PATH:-$DEPLOY_PATH/share/data}}"
export INSTANCE_ID
export RPC_BUS_ID="$BUS_ID"
export WS_PORT
export PROCESS_NAME="${PROCESS_NAME:-techhaven-gateway}-$NAME"
export MODULE_PATH="$DEPLOY_PATH/module-gateway"

CONF_DIR="$ROOT/$NAME/conf"
mkdir -p "$CONF_DIR"

render_one() {
    local tpl="$1" out="$2"
    if command -v envsubst >/dev/null 2>&1; then
        envsubst < "$tpl" > "$out"
    else
        awk '{
            while (match($0, /\$\{[A-Za-z_][A-Za-z0-9_]*\}/)) {
                name = substr($0, RSTART + 2, RLENGTH - 3)
                $0 = substr($0, 1, RSTART - 1) ENVIRON[name] substr($0, RSTART + RLENGTH)
            }
            print
        }' "$tpl" > "$out"
    fi
    if grep -qE '\$\{[A-Za-z_][A-Za-z0-9_]*\}' "$out"; then
        echo "错误: $out 中存在未替换的占位符，请检查 $ENV_FILE 是否缺变量" >&2
        exit 1
    fi
}

for tpl in "$TEMPLATE_DIR"/*.yml.tpl; do
    [ -f "$tpl" ] || continue
    render_one "$tpl" "$CONF_DIR/$(basename "${tpl%.tpl}")"
done

cat > "$ROOT/$NAME/instance.env" <<ENVEOF
ROLE=gateway
NAME=$NAME
PROCESS_NAME=$PROCESS_NAME
INSTANCE_ID=$INSTANCE_ID
HTTP_PORT=
WS_PORT=$WS_PORT
RPC_BUS_ID=$BUS_ID
DEPLOY_PATH=$DEPLOY_PATH
INSTANCE_DIR=$DEPLOY_PATH/$NAME
LOG_ROOT=$LOG_ROOT
LOG_DIR=$LOG_DIR
PID_FILE=$PID_FILE
DATA_PATH=$DATA_PATH
MODULE_PATH=$MODULE_PATH
ENVEOF

echo "==> Gateway [$NAME] 配置已生成"
echo "    conf    : $CONF_DIR"
echo "    logs    : $LOG_DIR"
echo "    ws      : $WS_PORT"
echo "    bus_id  : $BUS_ID"
echo "    module  : $MODULE_PATH"

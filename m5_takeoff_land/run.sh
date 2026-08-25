#!/bin/bash
# 统一启动入口
#   屏幕      : 只显示有效信息
#   .clean.log: 过滤后的干净日志(用这个复盘)
#   .full.log : 全量原始日志(排查 SDK 问题时才看)
#
# 路径自解析, 不再硬编码 /open_app/DC_M4D_Dev:
#   - 脚本放在 app 目录内   -> 找 <脚本目录>/build/bin/m5_takeoff_land
#   - 脚本放在 app 上一级   -> 找 <脚本目录>/m5_takeoff_land/build/bin/m5_takeoff_land
#     (妙算 3 的历史部署位置 /open_app/DC_M4D_Dev/run.sh 属于这一种)
#   两种布局都能工作, 所以旧文档里的命令仍然有效。
#   需要覆盖时用 M5_BIN / M5_LOG_DIR 环境变量。

SELF_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

CANDIDATES=(
  "$SELF_DIR/build/bin/m5_takeoff_land"
  "$SELF_DIR/m5_takeoff_land/build/bin/m5_takeoff_land"
)

BIN="${M5_BIN:-}"
if [ -z "$BIN" ]; then
  for cand in "${CANDIDATES[@]}"; do
    if [ -x "$cand" ]; then BIN="$cand"; break; fi
  done
fi

if [ -z "$BIN" ] || [ ! -x "$BIN" ]; then
  {
    echo "找不到可执行文件, 先编译:"
    echo "    cd $SELF_DIR && mkdir -p build && cd build && cmake .. && make -j4"
    echo "已查找:"
    for cand in "${CANDIDATES[@]}"; do echo "    $cand"; done
    echo "也可显式指定: M5_BIN=/path/to/m5_takeoff_land $0 ..."
  } >&2
  exit 1
fi

# APP_DIR = 二进制所在的 app 目录 (build/bin 往上两级)
APP_DIR=$(cd "$(dirname "$BIN")/../.." && pwd)

# 日志默认落在 app 目录的上一级, 与既有习惯一致 (/open_app/DC_M4D_Dev/run_*.log)。
# 真飞时机身 USB 已拔除, 看不到 stdout, 日志是唯一记录 —— 写不进去必须立刻发现。
LOG_DIR="${M5_LOG_DIR:-$(dirname "$APP_DIR")}"
if [ ! -w "$LOG_DIR" ]; then
  echo "警告: 日志目录不可写, 回退到 app 目录: $LOG_DIR -> $APP_DIR" >&2
  LOG_DIR="$APP_DIR"
fi
if [ ! -w "$LOG_DIR" ]; then
  echo "错误: 日志目录不可写, 拒绝启动 (真飞时日志是唯一记录): $LOG_DIR" >&2
  exit 1
fi

TS=$(date +%Y%m%d_%H%M%S)
FULL=$LOG_DIR/run_${TS}.full.log
CLEAN=$LOG_DIR/run_${TS}.clean.log

# SDK 自身缺陷产生的噪音, 与业务无关
NOISE='hal_usb_bulk\.c|Too many open files|dji_command\.c:769|dji_sdk_state_push\.c|dji_core\.c:(374|402)|Anti reg product|^[[:space:]]*$'

ulimit -n 8192 2>/dev/null

# 二进制无参数启动时进入 Widget 服务模式(DPK 需要这个默认值)。
# 命令行侧保持原有习惯: 不给模式参数就是 dry-run。
MODE_GIVEN=0
for a in "$@"; do
  case "$a" in
    --full|--motor-test|--widget|--dry-run) MODE_GIVEN=1 ;;
  esac
done

EXTRA=()
if [ "$MODE_GIVEN" -eq 0 ]; then
  EXTRA+=(--dry-run)
fi

stdbuf -o0 -e0 "$BIN" "${EXTRA[@]}" "$@" --log "$FULL" 2>&1 \
  | grep -vE "$NOISE" | tee "$CLEAN"

echo ""
echo "干净日志: $CLEAN"
echo "完整日志: $FULL  ($(du -h "$FULL" 2>/dev/null | cut -f1))"

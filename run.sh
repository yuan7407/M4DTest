#!/bin/bash
# 统一启动入口
#   屏幕      : 只显示有效信息
#   .clean.log: 过滤后的干净日志(用这个复盘)
#   .full.log : 全量原始日志(排查 SDK 问题时才看)

BIN=/open_app/DC_M4D_Dev/m5_takeoff_land/build/bin/m5_takeoff_land
TS=$(date +%Y%m%d_%H%M%S)
FULL=/open_app/DC_M4D_Dev/run_${TS}.full.log
CLEAN=/open_app/DC_M4D_Dev/run_${TS}.clean.log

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

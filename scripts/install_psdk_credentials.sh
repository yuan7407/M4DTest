#!/usr/bin/env bash
#
# 校验本地 DJI 凭证头, 并安装到 PSDK sample 树。
#
# 用法:
#   bash scripts/install_psdk_credentials.sh --check-only   只校验, 不复制
#   bash scripts/install_psdk_credentials.sh                校验并安装 (C sample)
#   bash scripts/install_psdk_credentials.sh --with-cpp     同时装 C++ sample
#
# 为什么需要这一步:
#   main.c 写的是 #include "dji_sdk_app_info.h", 靠 CMakeLists.txt 里
#   include_directories(${MANIFOLD3}/application) 解析到 PSDK sample 树里那一份。
#   所以凭证不是"配置项", 而是编译依赖 —— 跳过这一步会直接找不到头文件。
#
# 校验内容:
#   - 凭证头存在、不是软链接、权限必须是 600
#   - 六个 USER_* 宏齐全, 没有占位符, APP_ID 全数字且 <=16 字节
#   - USER_BAUD_RATE 仍是 460800
#   - PSDK 检出在固定 commit 上
#   - m5_takeoff_land/app_json/app.json 的 user_app_id 与 USER_APP_ID 一致
#     (校验的是本项目的 DPK 清单, 不是官方 sample 的 app.json —— 我们从不
#      构建官方 sample。凭证轮换后忘改这个字段, DPK 会装不上。)
#
# 任何一项不通过都不会碰 SDK 里的文件。全程不打印任何密钥值。
#
set -Eeuo pipefail

EXPECTED_PSDK_COMMIT="9af08536df3671ed77aee02f1f2e4173b0e0f558"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
PSDK_DIR="${PSDK_DIR:-${ROOT_DIR}/vendor/Payload-SDK}"
CREDENTIALS_FILE="${DJI_CREDENTIALS_FILE:-${ROOT_DIR}/m5_takeoff_land/config/dji_sdk_app_info.h}"
# 校验本项目自己的 DPK 清单, 而不是官方 sample 的 app.json ——
# 我们从不构建官方 sample, 打包用的是 m5_takeoff_land/app_json/app.json。
APP_JSON="${DJI_APP_JSON:-${ROOT_DIR}/m5_takeoff_land/app_json/app.json}"
C_HEADER="${PSDK_DIR}/samples/sample_c/platform/linux/manifold3/application/dji_sdk_app_info.h"
CPP_HEADER="${PSDK_DIR}/samples/sample_c++/platform/linux/manifold3/application/dji_sdk_app_info.h"

install_cpp=false
check_only=false

fail() {
    printf 'ERROR: %s\n' "$*" >&2
    exit 1
}

usage() {
    cat <<'USAGE'
Usage: bash scripts/install_psdk_credentials.sh [--check-only] [--with-cpp]

Validates the ignored local DJI credential header, the pinned PSDK checkout,
and app.json consistency. By default, installs the header into the C Manifold 3
sample only. Values are never printed.

Options:
  --check-only  Validate without copying credentials into the SDK checkout.
  --with-cpp    Also install into the separate C++ Manifold 3 sample header.
  -h, --help    Show this help.

Optional environment variables:
  PSDK_DIR              Override the Payload-SDK checkout.
  DJI_CREDENTIALS_FILE  Override the ignored local credential header
                        (default m5_takeoff_land/config/dji_sdk_app_info.h).
  DJI_APP_JSON          Override the app.json checked for APP ID consistency
                        (default m5_takeoff_land/app_json/app.json).
USAGE
}

while (($# > 0)); do
    case "$1" in
        --check-only)
            check_only=true
            ;;
        --with-cpp)
            install_cpp=true
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            usage >&2
            fail "unknown argument: $1"
            ;;
    esac
    shift
done

command -v git >/dev/null 2>&1 || fail "git is required"
command -v python3 >/dev/null 2>&1 || fail "python3 is required"

[[ -d "${PSDK_DIR}/.git" ]] || fail "PSDK checkout not found: ${PSDK_DIR}; run bash scripts/fetch_psdk.sh"
actual_commit="$(git -C "${PSDK_DIR}" rev-parse HEAD 2>/dev/null || true)"
[[ "${actual_commit}" == "${EXPECTED_PSDK_COMMIT}" ]] || \
    fail "PSDK commit is '${actual_commit:-unreadable}', expected ${EXPECTED_PSDK_COMMIT}"

[[ -f "${CREDENTIALS_FILE}" ]] || fail "local credential file not found: ${CREDENTIALS_FILE}"
[[ ! -L "${CREDENTIALS_FILE}" ]] || fail "credential file must not be a symbolic link: ${CREDENTIALS_FILE}"

if [[ "$(uname -s)" == "Darwin" ]]; then
    credential_mode="$(stat -f '%Lp' "${CREDENTIALS_FILE}")"
else
    credential_mode="$(stat -c '%a' "${CREDENTIALS_FILE}")"
fi
[[ "${credential_mode}" == "600" ]] || \
    fail "credential file mode is ${credential_mode}; run chmod 600 '${CREDENTIALS_FILE}'"

header_app_id="$(python3 - "${CREDENTIALS_FILE}" <<'PY'
import re
import sys
from pathlib import Path

path = Path(sys.argv[1])
required = (
    "USER_APP_NAME",
    "USER_APP_ID",
    "USER_APP_KEY",
    "USER_APP_LICENSE",
    "USER_DEVELOPER_ACCOUNT",
    "USER_BAUD_RATE",
)
pattern = re.compile(r'^\s*#define\s+(USER_[A-Z_]+)\s+"([^"\r\n]*)"\s*$')
values = {}
for line in path.read_text(encoding="utf-8").splitlines():
    match = pattern.match(line)
    if match and match.group(1) in required:
        name = match.group(1)
        if name in values:
            print(f"ERROR: duplicate macro: {name}", file=sys.stderr)
            raise SystemExit(1)
        values[name] = match.group(2)

missing = [name for name in required if name not in values]
if missing:
    print("ERROR: missing credential macros: " + ", ".join(missing), file=sys.stderr)
    raise SystemExit(1)

incomplete = [
    name for name, value in values.items()
    if not value or "REPLACE_WITH_" in value or value.startswith("your_")
]
if incomplete:
    print("ERROR: credential macros still incomplete: " + ", ".join(incomplete), file=sys.stderr)
    raise SystemExit(1)

if not values["USER_APP_ID"].isdigit() or len(values["USER_APP_ID"].encode()) > 16:
    print("ERROR: USER_APP_ID must contain only digits and be at most 16 bytes", file=sys.stderr)
    raise SystemExit(1)
if values["USER_BAUD_RATE"] != "460800":
    print("ERROR: USER_BAUD_RATE must remain 460800 for the official Manifold 3 sample", file=sys.stderr)
    raise SystemExit(1)

# APP ID is non-secret metadata; no key, license, or account value is emitted.
print(values["USER_APP_ID"])
PY
)" || fail "credential header validation failed; no SDK file was modified"

[[ -f "${APP_JSON}" ]] || fail "app.json not found: ${APP_JSON}"
app_json_id="$(python3 - "${APP_JSON}" <<'PY'
import json
import re
import sys
from pathlib import Path

path = Path(sys.argv[1])
try:
    data = json.loads(path.read_text(encoding="utf-8"))
except (OSError, UnicodeError, json.JSONDecodeError) as exc:
    print(f"ERROR: invalid app.json: {exc}", file=sys.stderr)
    raise SystemExit(1)

app_id = data.get("user_app_id")
platform = data.get("platform")
version = data.get("firmware_version")
if not isinstance(app_id, str) or not app_id.isdigit() or len(app_id.encode()) > 16:
    print("ERROR: app.json.user_app_id must be a digit string of at most 16 bytes", file=sys.stderr)
    raise SystemExit(1)
if platform != "manifold3":
    print("ERROR: app.json.platform must be manifold3", file=sys.stderr)
    raise SystemExit(1)
if not isinstance(version, str) or not re.fullmatch(r"\d+\.\d+\.\d+\.\d+", version):
    print("ERROR: app.json.firmware_version must use xx.xx.xx.xx numeric form", file=sys.stderr)
    raise SystemExit(1)
if any(int(part) > 99 for part in version.split(".")):
    print("ERROR: each app.json.firmware_version segment must be between 0 and 99", file=sys.stderr)
    raise SystemExit(1)
print(app_id)
PY
)" || fail "app.json validation failed; no SDK file was modified"

[[ "${header_app_id}" == "${app_json_id}" ]] || \
    fail "app.json.user_app_id does not match USER_APP_ID; update the non-secret app.json field explicitly. No SDK file was modified."

targets=("${C_HEADER}")
if [[ "${install_cpp}" == true ]]; then
    targets+=("${CPP_HEADER}")
fi
for target in "${targets[@]}"; do
    [[ -f "${target}" ]] || fail "official sample header not found: ${target}"
done

if [[ "${check_only}" == true ]]; then
    printf 'Credential installation checks passed; secret values were not printed or copied.\n'
    exit 0
fi

command -v install >/dev/null 2>&1 || fail "install command is required"
umask 077
for target in "${targets[@]}"; do
    install -m 600 "${CREDENTIALS_FILE}" "${target}"
    printf 'Installed credential header without printing values: %s\n' "${target}"
done

printf 'PSDK credential installation complete at pinned commit %s.\n' "${EXPECTED_PSDK_COMMIT}"

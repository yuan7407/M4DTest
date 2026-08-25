#!/usr/bin/env bash
#
# 拉取固定版本的 DJI Payload SDK。
#
# 用法:
#   bash scripts/fetch_psdk.sh [目标目录]
#   默认目标目录 vendor/Payload-SDK; 在妙算 3 上一般传
#   /open_app/DC_M4D_Dev/Payload-SDK
#
# 为什么不直接 git clone:
#   版本必须钉死在 tag 3.16.0 / commit 9af0853。跟随 master 会让"同一份源码
#   在两台机器上行为不同"这种问题无法排查, 而本项目的 11 条实测缺陷全部是
#   在这一个 commit 上取证的。
#   已存在的检出会先校验 commit; 不一致就报错退出, 绝不改动或覆盖它。
#
# 注意:
#   妙算 3 走 4G 时延迟 200-1200ms, clone 很慢。建议在办公机上拉好再 rsync
#   过去。妙算 3 上没有 curl, 本脚本只用 git。
#
set -Eeuo pipefail

PSDK_REPOSITORY="https://github.com/dji-sdk/Payload-SDK.git"
PSDK_TAG="3.16.0"
PSDK_COMMIT="9af08536df3671ed77aee02f1f2e4173b0e0f558"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
DESTINATION="${1:-${ROOT_DIR}/vendor/Payload-SDK}"

fail() {
    printf 'ERROR: %s\n' "$*" >&2
    exit 1
}

command -v git >/dev/null 2>&1 || fail "git is required"

if [[ -e "${DESTINATION}" ]]; then
    [[ -d "${DESTINATION}/.git" ]] || fail "destination exists but is not a Git checkout: ${DESTINATION}"

    actual_commit="$(git -C "${DESTINATION}" rev-parse HEAD)"
    if [[ "${actual_commit}" != "${PSDK_COMMIT}" ]]; then
        fail "existing checkout is ${actual_commit}; expected ${PSDK_COMMIT}. It was not modified."
    fi

    if [[ -n "$(git -C "${DESTINATION}" status --porcelain)" ]]; then
        printf 'WARNING: checkout matches the pinned commit but has local changes: %s\n' "${DESTINATION}" >&2
    fi

    printf 'PSDK checkout already verified: %s\n' "${DESTINATION}"
    exit 0
fi

mkdir -p "$(dirname "${DESTINATION}")"
printf 'Cloning DJI Payload-SDK tag %s...\n' "${PSDK_TAG}"
git clone --depth 1 --branch "${PSDK_TAG}" "${PSDK_REPOSITORY}" "${DESTINATION}"

actual_commit="$(git -C "${DESTINATION}" rev-parse HEAD)"
if [[ "${actual_commit}" != "${PSDK_COMMIT}" ]]; then
    fail "commit verification failed: got ${actual_commit}, expected ${PSDK_COMMIT}. Checkout was left in place for inspection."
fi

printf 'Verified PSDK %s at %s\n' "${PSDK_TAG}" "${PSDK_COMMIT}"
printf 'Location: %s\n' "${DESTINATION}"

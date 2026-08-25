#!/usr/bin/env bash
set -Eeuo pipefail

MODE="${1:-host}"
EXPECTED_PSDK_COMMIT="9af08536df3671ed77aee02f1f2e4173b0e0f558"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
PSDK_DIR="${PSDK_DIR:-${ROOT_DIR}/vendor/Payload-SDK}"
CREDENTIALS_FILE="${DJI_CREDENTIALS_FILE:-${ROOT_DIR}/m5_takeoff_land/config/dji_sdk_app_info.h}"

failures=0
warnings=0

ok() {
    printf 'OK: %s\n' "$*"
}

warn() {
    printf 'WARNING: %s\n' "$*" >&2
    warnings=$((warnings + 1))
}

fail() {
    printf 'FAIL: %s\n' "$*" >&2
    failures=$((failures + 1))
}

require_command() {
    local command_name="$1"
    if command -v "${command_name}" >/dev/null 2>&1; then
        ok "${command_name} -> $(command -v "${command_name}")"
    else
        fail "required command not found: ${command_name}"
    fi
}

usage() {
    cat <<'USAGE'
Usage: bash scripts/check_environment.sh [host|build|package]

  host     Check repository/editor host tools. macOS is allowed but reported as
           non-build-capable for DJI's AArch64 PSDK library.
  build    Require Linux compiler tools and the pinned PSDK checkout.
  package  Run build checks and also require a completed local credential file,
           GNU Bash 4+, Python 3, dpkg-deb, and DJI's DPK packaging tool.

Optional environment variables:
  PSDK_DIR              Override the Payload-SDK checkout path.
  DJI_CREDENTIALS_FILE  Override the local credential header path.
USAGE
}

case "${MODE}" in
    host|build|package)
        ;;
    --help|-h)
        usage
        exit 0
        ;;
    *)
        usage >&2
        exit 2
        ;;
esac

os_name="$(uname -s)"
architecture="$(uname -m)"
printf 'Mode: %s\nOS: %s\nArchitecture: %s\nProject: %s\n\n' "${MODE}" "${os_name}" "${architecture}" "${ROOT_DIR}"

require_command bash
require_command git

if [[ "${os_name}" == "Darwin" ]]; then
    if [[ "${MODE}" == "host" ]]; then
        warn "macOS is an editing/static-validation host only; it cannot link DJI's AArch64 PSDK library"
    else
        fail "${MODE} mode requires Linux; use Manifold 3 or an Ubuntu 22.04 cross-build host"
    fi
elif [[ "${os_name}" == "Linux" ]]; then
    ok "Linux build-family host detected"
else
    if [[ "${MODE}" == "host" ]]; then
        warn "unverified host OS: ${os_name}"
    else
        fail "unsupported build OS: ${os_name}"
    fi
fi

if [[ "${MODE}" == "build" || "${MODE}" == "package" ]]; then
    if [[ "${os_name}" == "Linux" ]]; then
        require_command cmake
        require_command make

        if [[ "${architecture}" == "aarch64" || "${architecture}" == "arm64" ]]; then
            require_command gcc
            require_command g++
            ok "native AArch64 compiler path selected"
        else
            require_command aarch64-linux-gnu-gcc
            require_command aarch64-linux-gnu-g++
            ok "AArch64 cross-compiler path selected"
        fi

        if [[ ! -d "${PSDK_DIR}/.git" ]]; then
            fail "pinned PSDK checkout not found at ${PSDK_DIR}; run bash scripts/fetch_psdk.sh"
        else
            actual_commit="$(git -C "${PSDK_DIR}" rev-parse HEAD 2>/dev/null || true)"
            if [[ "${actual_commit}" == "${EXPECTED_PSDK_COMMIT}" ]]; then
                ok "PSDK commit ${actual_commit}"
            else
                fail "PSDK commit is '${actual_commit:-unreadable}', expected ${EXPECTED_PSDK_COMMIT}"
            fi

            library_path="${PSDK_DIR}/psdk_lib/lib/aarch64-linux-gnu-gcc/libpayloadsdk.a"
            if [[ -f "${library_path}" ]]; then
                ok "AArch64 PSDK static library found"
            else
                fail "AArch64 PSDK static library missing: ${library_path}"
            fi
        fi
    else
        printf 'SKIP: Linux compiler, SDK, and package checks are not applicable on %s\n' "${os_name}"
    fi
fi

if [[ "${MODE}" == "package" && "${os_name}" == "Linux" ]]; then
    require_command python3
    require_command dpkg-deb
    if ((BASH_VERSINFO[0] >= 4)); then
        ok "GNU Bash ${BASH_VERSION} supports mapfile required by build_dpk.sh"
    else
        fail "GNU Bash 4+ is required because build_dpk.sh uses mapfile; found ${BASH_VERSION}"
    fi

    if [[ ! -f "${CREDENTIALS_FILE}" ]]; then
        fail "local credential file not found: ${CREDENTIALS_FILE}"
    elif grep -q 'REPLACE_WITH_' "${CREDENTIALS_FILE}"; then
        fail "credential file still contains placeholders: ${CREDENTIALS_FILE}"
    else
        ok "credential file exists and placeholders are absent (values were not printed)"
    fi

    dpk_tool="${PSDK_DIR}/tools/build_dpk/build_dpk.sh"
    if [[ -f "${dpk_tool}" ]]; then
        ok "DPK tool found: ${dpk_tool}"
    else
        fail "DPK tool missing: ${dpk_tool}"
    fi
fi

printf '\nSummary: %d failure(s), %d warning(s)\n' "${failures}" "${warnings}"
if (( failures > 0 )); then
    exit 1
fi

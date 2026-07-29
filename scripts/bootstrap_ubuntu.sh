#!/usr/bin/env bash
set -Eeuo pipefail

MODE="${1:---check-only}"
PACKAGES=(
    ca-certificates
    git
    cmake
    build-essential
    gcc-aarch64-linux-gnu
    g++-aarch64-linux-gnu
)

fail() {
    printf 'ERROR: %s\n' "$*" >&2
    exit 1
}

usage() {
    cat <<'USAGE'
Usage:
  bash scripts/bootstrap_ubuntu.sh --check-only
  bash scripts/bootstrap_ubuntu.sh --install

This script is only for an Ubuntu 22.04 build host. Do not run it on macOS
or use it to replace the software environment supplied on Manifold 3.

--check-only  Inspect required commands without modifying the system.
--install     Update apt metadata, resolve exact candidate versions from the
              configured Ubuntu 22.04 repositories, then install each package
              as package=exact-version.
USAGE
}

case "${MODE}" in
    --check-only|--install)
        ;;
    --help|-h)
        usage
        exit 0
        ;;
    *)
        usage >&2
        fail "unknown option: ${MODE}"
        ;;
esac

[[ -r /etc/os-release ]] || fail "/etc/os-release is missing; Ubuntu 22.04 is required"
# shellcheck disable=SC1091
source /etc/os-release
[[ "${ID:-}" == "ubuntu" ]] || fail "unsupported OS '${ID:-unknown}'; Ubuntu 22.04 is required"
[[ "${VERSION_ID:-}" == "22.04" ]] || fail "unsupported Ubuntu ${VERSION_ID:-unknown}; exactly 22.04 is required"

printf 'Host OS: Ubuntu %s (%s)\n' "${VERSION_ID}" "$(uname -m)"

if [[ "${MODE}" == "--install" ]]; then
    command -v sudo >/dev/null 2>&1 || fail "sudo is required for --install"
    sudo apt-get update

    exact_specs=()
    for package in "${PACKAGES[@]}"; do
        candidate="$(apt-cache policy "${package}" | awk '/Candidate:/ {print $2; exit}')"
        [[ -n "${candidate}" && "${candidate}" != "(none)" ]] || fail "no apt candidate found for ${package}"
        exact_specs+=("${package}=${candidate}")
    done

    printf 'Installing resolved exact package versions:\n'
    printf '  %s\n' "${exact_specs[@]}"
    sudo apt-get install --no-install-recommends "${exact_specs[@]}"
fi

required_commands=(git cmake make aarch64-linux-gnu-gcc aarch64-linux-gnu-g++)
missing=0
for command_name in "${required_commands[@]}"; do
    if command -v "${command_name}" >/dev/null 2>&1; then
        printf 'OK: %-28s %s\n' "${command_name}" "$(command -v "${command_name}")"
    else
        printf 'MISSING: %s\n' "${command_name}" >&2
        missing=$((missing + 1))
    fi
done

if (( missing > 0 )); then
    fail "${missing} required command(s) are missing"
fi

printf '\nTool versions:\n'
git --version
cmake --version | sed -n '1p'
aarch64-linux-gnu-gcc --version | sed -n '1p'
aarch64-linux-gnu-g++ --version | sed -n '1p'
printf 'Ubuntu cross-build prerequisites are ready.\n'

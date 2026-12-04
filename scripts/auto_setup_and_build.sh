#!/usr/bin/env bash
# ==============================================================================
# digiKam (modern-qt6) 跨平台自動偵測安裝與建置腳本
# 支援：macOS (Homebrew + KDE Craft) / Linux (apt / dnf / pacman) / Windows (MSYS2/Git Bash -> 呼叫 PowerShell/Craft)
# ==============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

MODE="all"       # all | deps | build
DRY_RUN=0
DO_INSTALL=1
CRAFT_ROOT="${CRAFT_ROOT:-${HOME}/CraftRoot}"

usage() {
    cat <<'EOF'
用法: ./scripts/auto_setup_and_build.sh [選項]

選項:
  --deps-only     僅自動偵測並安裝相依套件 / 初始化環境
  --build-only    僅執行編譯（不重新安裝系統套件）
  --no-install    編譯後不執行 install 步驟
  --dry-run       僅顯示偵測結果與預計執行指令，不實際變更系統
  -h, --help      顯示本說明
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --deps-only)  MODE="deps"; shift ;;
        --build-only) MODE="build"; shift ;;
        --no-install) DO_INSTALL=0; shift ;;
        --dry-run)    DRY_RUN=1; shift ;;
        -h|--help)    usage; exit 0 ;;
        *) echo "未知參數: $1"; usage; exit 1 ;;
    esac
done

log()  { printf '[digiKam-Setup] %s\n' "$*"; }
run()  {
    if [[ "${DRY_RUN}" -eq 1 ]]; then
        printf '[DRY-RUN] %s\n' "$*"
    else
        "$@"
    fi
}

OS_NAME="$(uname -s)"
ARCH_NAME="$(uname -m)"
log "偵測作業系統: ${OS_NAME} (${ARCH_NAME})"
log "專案根目錄: ${REPO_ROOT}"

# ------------------------------------------------------------------------------
# macOS (KDE Craft + Qt6)
# ------------------------------------------------------------------------------
setup_macos() {
    if ! xcode-select -p >/dev/null 2>&1; then
        log "錯誤：未偵測到 Xcode Command Line Tools，請先執行 xcode-select --install"
        exit 1
    fi

    if command -v brew >/dev/null 2>&1; then
        log "偵測到 Homebrew，檢查必要基礎工具 (ninja, cmake, ffmpeg)..."
        for pkg in cmake ninja ffmpeg; do
            if ! command -v "${pkg}" >/dev/null 2>&1; then
                run brew install "${pkg}"
            fi
        done
    fi

    if [[ ! -d "${CRAFT_ROOT}/craft" ]]; then
        log "未偵測到 CraftRoot (${CRAFT_ROOT})，開始初始化 KDE Craft..."
        run mkdir -p "${CRAFT_ROOT}"
        run curl -L "https://raw.githubusercontent.com/KDE/craft/master/setup/CraftBootstrap.py" \
            -o "${CRAFT_ROOT}/CraftBootstrap.py"
        run python3 "${CRAFT_ROOT}/CraftBootstrap.py" --prefix "${CRAFT_ROOT}"
    else
        log "偵測到現有 CraftRoot: ${CRAFT_ROOT}"
    fi

    local bp_ini="${CRAFT_ROOT}/etc/BlueprintSettings.ini"
    if [[ -f "${bp_ini}" ]] && ! grep -q "srcDir = ${REPO_ROOT}" "${bp_ini}"; then
        log "將本地專案路徑寫入 ${bp_ini}..."
        if [[ "${DRY_RUN}" -eq 0 ]]; then
            cat >> "${bp_ini}" <<EOF

[kde/applications/marble]
args = -DBUILD_MARBLE_APPS=OFF

[extragear/digikam]
srcDir = ${REPO_ROOT}
EOF
        fi
    fi

    if [[ "${MODE}" != "build" ]]; then
        log "檢查 Craft Qt6 / Boost 相依套件..."
        if [[ "${DRY_RUN}" -eq 0 ]]; then
            # shellcheck disable=SC1091
            source "${CRAFT_ROOT}/craft/craftenv.sh"
            craft libs/qt6/qtscxml
            craft libs/boost
        else
            echo "[DRY-RUN] source ${CRAFT_ROOT}/craft/craftenv.sh && craft libs/qt6/qtscxml libs/boost"
        fi
    fi
}

build_macos() {
    local craft_build="${CRAFT_ROOT}/build/extragear/digikam/work/build"
    local craft_ninja="${CRAFT_ROOT}/dev-utils/bin/ninja"

    if [[ -d "${craft_build}" && -x "${craft_ninja}" ]]; then
        log "偵測到既有 Craft 編譯目錄，執行快速增量編譯..."
        if [[ "${DO_INSTALL}" -eq 1 ]]; then
            run "${craft_ninja}" -C "${craft_build}" install
        else
            run "${craft_ninja}" -C "${craft_build}"
        fi
    else
        log "透過 KDE Craft 執行完整編譯與安裝..."
        if [[ "${DRY_RUN}" -eq 0 ]]; then
            # shellcheck disable=SC1091
            source "${CRAFT_ROOT}/craft/craftenv.sh"
            craft digikam
        else
            echo "[DRY-RUN] source ${CRAFT_ROOT}/craft/craftenv.sh && craft digikam"
        fi
    fi

    if [[ "${DRY_RUN}" -eq 0 && -x "${CRAFT_ROOT}/bin/digikam.app/Contents/MacOS/digikam" ]]; then
        log "驗證執行檔版本："
        "${CRAFT_ROOT}/bin/digikam.app/Contents/MacOS/digikam" --version || true
    fi
}

# ------------------------------------------------------------------------------
# Linux (apt / dnf / pacman)
# ------------------------------------------------------------------------------
setup_linux() {
    if command -v apt-get >/dev/null 2>&1; then
        log "偵測到 APT (Ubuntu/Debian)"
        run sudo apt-get update
        run sudo apt-get install -y build-essential cmake ninja-build git pkg-config gettext \
            qt6-base-dev qt6-multimedia-dev qt6-scxml-dev qt6-svg-dev qt6-tools-dev \
            extra-cmake-modules libkf6i18n-dev libkf6config-dev libkf6kio-dev \
            libkf6xmlgui-dev libkf6coreaddons-dev libkf6solid-dev \
            libopencv-dev libexiv2-dev liblcms2-dev libjpeg-dev libpng-dev libtiff-dev \
            libboost-all-dev ffmpeg
    elif command -v dnf >/dev/null 2>&1; then
        log "偵測到 DNF (Fedora/RHEL)"
        run sudo dnf install -y gcc-c++ cmake ninja-build git pkgconf-pkg-config gettext \
            qt6-qtbase-devel qt6-qtmultimedia-devel qt6-qtscxml-devel qt6-qtsvg-devel \
            extra-cmake-modules kf6-ki18n-devel kf6-kconfig-devel kf6-kio-devel \
            kf6-kxmlgui-devel kf6-kcoreaddons-devel kf6-solid-devel \
            opencv-devel exiv2-devel lcms2-devel libjpeg-turbo-devel libpng-devel libtiff-devel \
            boost-devel ffmpeg
    elif command -v pacman >/dev/null 2>&1; then
        log "偵測到 Pacman (Arch Linux)"
        run sudo pacman -S --needed --noconfirm base-devel cmake ninja git pkgconf gettext \
            qt6-base qt6-multimedia qt6-scxml qt6-svg \
            extra-cmake-modules ki18n kconfig kio kxmlgui kcoreaddons solid \
            opencv exiv2 lcms2 libjpeg-turbo libpng libtiff boost ffmpeg
    else
        log "錯誤：無法辨識的 Linux 套件管理器，請參閱 CROSS_PLATFORM_BUILD.md 手動安裝依賴。"
        exit 1
    fi
}

build_linux() {
    local build_dir="${REPO_ROOT}/build"
    local jobs
    jobs="$(nproc 2>/dev/null || echo 4)"

    run cmake -S "${REPO_ROOT}" -B "${build_dir}" -G Ninja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DBUILD_TESTING=OFF
    run cmake --build "${build_dir}" -j "${jobs}"

    if [[ "${DO_INSTALL}" -eq 1 ]]; then
        run sudo cmake --install "${build_dir}"
    fi
}

# ------------------------------------------------------------------------------
# Main dispatch
# ------------------------------------------------------------------------------
case "${OS_NAME}" in
    Darwin)
        if [[ "${MODE}" != "build" ]]; then
            setup_macos
        fi
        if [[ "${MODE}" != "deps" ]]; then
            build_macos
        fi
        ;;
    Linux)
        if [[ "${MODE}" != "build" ]]; then
            setup_linux
        fi
        if [[ "${MODE}" != "deps" ]]; then
            build_linux
        fi
        ;;
    MINGW*|MSYS*|CYGWIN*)
        log "偵測到 Windows Shell 環境，轉交 PowerShell 腳本 scripts/auto_setup_windows.ps1..."
        run powershell.exe -ExecutionPolicy Bypass -File "${SCRIPT_DIR}/auto_setup_windows.ps1"
        ;;
    *)
        log "不支援的作業系統: ${OS_NAME}"
        exit 1
        ;;
esac

log "完成。"

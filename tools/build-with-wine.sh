#!/usr/bin/env bash
# Build the DIYRuZ Flower firmware with IAR EW8051 under Wine.
#
# Usage:
#   ./build-with-wine.sh setup  /path/to/EW8051-installer.exe /path/to/Z-Stack_3.0.2-installer.exe
#   ./build-with-wine.sh build  [branch] [configuration]     (defaults: master, DIYRuZ_Flower)
#
# Needs: wine (>= 8), git. The IAR installer, an IAR evaluation/licence and the
# TI Z-Stack 3.0.2 installer have to be downloaded beforehand (both need accounts).
set -euo pipefail

export WINEPREFIX="${WINEPREFIX:-$HOME/.wine-iar}"
export WINEDEBUG="${WINEDEBUG:--all}"
REPO_URL="${REPO_URL:-https://github.com/linuxrrze/flower.git}"
ZSTACK_DIR="$WINEPREFIX/drive_c/Texas Instruments/Z-Stack 3.0.2"
# All relative paths in CC2530DB/GenericApp.ewp assume this location:
FLOWER_DIR="$ZSTACK_DIR/Projects/zstack/HomeAutomation/flower"

die() { echo "error: $*" >&2; exit 1; }
pause() { read -r -p "$* -- press Enter when done " _; }

find_iarbuild() {
    find "$WINEPREFIX/drive_c" -iname IarBuild.exe -ipath '*common/bin*' 2>/dev/null | head -1
}

# The project's pre-build step runs `Python.exe ver.py` (writes the build date to
# Source/version.c), so a Windows Python must be on the Wine PATH. The embeddable
# zip from python.org needs no installer.
PYTHON_EMBED_VERSION="${PYTHON_EMBED_VERSION:-3.12.8}"
PYTHON_EMBED_DIR="$WINEPREFIX/drive_c/python-embed"
ensure_windows_python() {
    if [ ! -f "$PYTHON_EMBED_DIR/python.exe" ]; then
        local url="https://www.python.org/ftp/python/$PYTHON_EMBED_VERSION/python-$PYTHON_EMBED_VERSION-embed-amd64.zip"
        local zip
        zip="$(mktemp --suffix=.zip)"
        echo "== Installing Windows Python $PYTHON_EMBED_VERSION (embeddable) for the pre-build step"
        if command -v curl >/dev/null; then
            curl -fsSL -o "$zip" "$url" || die "download failed: $url"
        else
            wget -q -O "$zip" "$url" || die "download failed: $url"
        fi
        mkdir -p "$PYTHON_EMBED_DIR"
        if command -v unzip >/dev/null; then
            unzip -q -o "$zip" -d "$PYTHON_EMBED_DIR"
        else
            python3 -m zipfile -e "$zip" "$PYTHON_EMBED_DIR"
        fi
        rm -f "$zip"
        [ -f "$PYTHON_EMBED_DIR/python.exe" ] || die "python.exe missing after unpacking $url"
    fi
    # prepended to the Windows PATH inside Wine
    export WINEPATH="C:\\python-embed${WINEPATH:+;$WINEPATH}"
    wine "$PYTHON_EMBED_DIR/python.exe" -c "print('   Windows Python OK')" 2>/dev/null \
        || die "Windows Python does not start under Wine ($PYTHON_EMBED_DIR/python.exe)"
}

ask_yes() { local a; read -r -p "$* [y/N] " a; [[ "$a" =~ ^[YyJj] ]]; }

# IAR's "...-Autorun.exe" is a start menu rendered as HTML; under Wine without
# Gecko it shows a white window. Prefer unpacking it and running the real setup.
install_iar() {
    local iar_installer="$1" extract setup_exe
    extract="$(dirname "$WINEPREFIX")/.iar-installer-unpacked"
    if command -v 7z >/dev/null; then
        echo "   Unpacking $(basename "$iar_installer") with 7z to $extract"
        rm -rf "$extract"; mkdir -p "$extract"
        if 7z x -y -o"$extract" "$iar_installer" >/dev/null 2>&1; then
            # the real installer: shallowest setup.exe, otherwise an .msi
            setup_exe=$(find "$extract" -iname 'setup.exe' -printf '%d %p\n' 2>/dev/null | sort -n | head -1 | cut -d' ' -f2-)
            [ -n "$setup_exe" ] || setup_exe=$(find "$extract" -iname '*.msi' 2>/dev/null | head -1)
        fi
        if [ -n "${setup_exe:-}" ]; then
            echo "   Starting the real installer: ${setup_exe#"$extract"/}"
            case "$setup_exe" in
                *.msi|*.MSI) wine msiexec /i "$setup_exe" || true ;;
                *) wine "$setup_exe" || true ;;
            esac
            pause "Finish the IAR installer"
            return
        fi
        echo "   No setup program found inside the package (contents: $(find "$extract" -maxdepth 2 | head -20 | tr '\n' ' '))"
    else
        echo "   7z not installed (Debian/Ubuntu: sudo apt install 7zip), cannot unpack the Autorun package."
    fi
    echo "   Falling back to the Autorun menu. It needs Wine Gecko (HTML renderer), otherwise it stays white."
    echo "   Wine now offers to download Gecko: click 'Install'."
    wine control appwiz.cpl install_gecko || true
    echo "   Starting the Autorun menu: choose the entry that installs IAR Embedded Workbench."
    wine "$iar_installer" || true
    pause "Finish the IAR installer"
}

setup() {
    local iar_installer="${1:-}" zstack_installer="${2:-}"
    command -v wine >/dev/null || die "wine is not installed (Debian/Ubuntu: sudo apt install wine)"

    echo "== Wine prefix: $WINEPREFIX"
    wineboot --init >/dev/null 2>&1 || true

    # 1. IAR Embedded Workbench
    if [ -n "$(find_iarbuild)" ]; then
        echo "== IAR already installed: $(find_iarbuild)"
    else
        [ -f "$iar_installer" ] || die "IAR installer not found: $iar_installer"
        echo "== Installing IAR Embedded Workbench for 8051 (keep the default installation folder)"
        install_iar "$iar_installer"
        [ -n "$(find_iarbuild)" ] || die "IAR is still not installed (no IarBuild.exe under $WINEPREFIX/drive_c)."
        echo "   OK: $(find_iarbuild)"
    fi

    # 2. Licence (cannot be detected reliably, so ask)
    if ask_yes "== Start the IAR License Manager to activate a licence?"; then
        local lm
        lm=$(find "$WINEPREFIX/drive_c" \( -iname 'LicenseManager.exe' -o -iname 'LightLicenseManager.exe' \) 2>/dev/null | head -1 || true)
        if [ -n "$lm" ]; then
            echo "   Starting $lm"
            wine "$lm" >/dev/null 2>&1 &
        else
            echo "   License Manager not found automatically; look in the IAR installation folder (common/bin)."
        fi
        echo "   If online activation fails under Wine, use the offline activation (file exchange) option."
        pause "Activate the licence"
    fi

    # 3. TI Z-Stack 3.0.2
    if [ -d "$ZSTACK_DIR/Components" ]; then
        echo "== Z-Stack already installed: $ZSTACK_DIR"
    else
        [ -f "$zstack_installer" ] || die "Z-Stack installer not found: $zstack_installer"
        echo "== Installing TI Z-Stack 3.0.2 (keep the default folder C:\\Texas Instruments\\Z-Stack 3.0.2)"
        wine "$zstack_installer" || true
        pause "Finish the Z-Stack installer"
        [ -d "$ZSTACK_DIR/Components" ] || die "Z-Stack not found at $ZSTACK_DIR"
    fi

    echo "== Setup done. Next: $0 build"
}

# Version for the firmware file name: APP_VERSION_STRING from Source/version.h.
# Builds of anything but the release tag of that version get "-dev-g<commit>",
# so a test build cannot be mistaken for the release file.
firmware_version() {
    local v commit
    commit=$(git -C "$FLOWER_DIR" rev-parse --short HEAD)
    v=$(sed -n 's/^#define APP_VERSION_STRING "\([^"]*\)".*/\1/p' "$FLOWER_DIR/Source/version.h" 2>/dev/null | tr -d '\r')
    if [ -z "$v" ]; then
        echo "g$commit" # older versions without a version string
    elif [ "$(git -C "$FLOWER_DIR" describe --tags --exact-match 2>/dev/null)" = "$v" ]; then
        echo "$v"
    else
        echo "$v-dev-g$commit"
    fi
}

build() {
    local branch="${1:-master}" config="${2:-DIYRuZ_Flower}"
    local iarbuild
    iarbuild=$(find_iarbuild)
    [ -n "$iarbuild" ] || die "IarBuild.exe not found, run '$0 setup' first"
    [ -d "$ZSTACK_DIR/Components" ] || die "Z-Stack not found at $ZSTACK_DIR"

    if [ ! -d "$FLOWER_DIR/.git" ]; then
        echo "== Cloning $REPO_URL ($branch)"
        git clone --recurse-submodules -b "$branch" "$REPO_URL" "$FLOWER_DIR"
    else
        echo "== Updating $FLOWER_DIR to $branch"
        # This clone is only for building: IAR converts GenericApp.ewp in place on every
        # build, which would block the update. Throw away changes to tracked files.
        if [ -n "$(git -C "$FLOWER_DIR" status --porcelain --untracked-files=no)" ]; then
            echo "   discarding local changes to tracked files (IAR's project conversion):"
            git -C "$FLOWER_DIR" status --short --untracked-files=no | sed 's/^/     /'
            git -C "$FLOWER_DIR" reset -q --hard
            git -C "$FLOWER_DIR" submodule foreach -q --recursive git reset -q --hard
        fi
        git -C "$FLOWER_DIR" fetch --tags origin
        git -C "$FLOWER_DIR" checkout "$branch"
        git -C "$FLOWER_DIR" pull --ff-only origin "$branch"
        git -C "$FLOWER_DIR" submodule update --init --recursive
    fi

    ensure_windows_python

    local ewp_win log
    ewp_win=$(winepath -w "$FLOWER_DIR/CC2530DB/GenericApp.ewp")
    log="$FLOWER_DIR/build-$config.log"
    echo "== Building configuration $config (log: $log)"
    set +e
    wine "$iarbuild" "$ewp_win" -build "$config" -log all 2>&1 | tr -d '\r' | tee "$log"
    local rc=${PIPESTATUS[0]}
    set -e

    local hex="$FLOWER_DIR/firmwares/$config.hex"
    if [ "$rc" -eq 0 ] && [ -f "$hex" ]; then
        local versioned
        versioned="$FLOWER_DIR/firmwares/$config-$(firmware_version).hex"
        cp "$hex" "$versioned"
        echo "== OK: $versioned"
        echo "   Flash with a CC Debugger, e.g. on Linux: cc-tool -e -w \"$versioned\""
    else
        echo "== Build failed (exit code $rc). Errors:"
        grep -E -i 'Error\[|Fatal error|Error while|Could not|ERROR,|undefined external|License' "$log" | head -30 || true
        echo "   Full log: $log"
        exit 1
    fi
}

case "${1:-}" in
    setup) shift; setup "$@" ;;
    build) shift; build "$@" ;;
    *)
        if [ -n "${1:-}" ]; then
            echo "error: unknown command '$1' (expected 'setup' or 'build')" >&2
            case "$1" in *.exe|*.EXE) echo "       did you mean: $0 setup$(printf " %q" "$@")" >&2 ;; esac
            echo >&2
        fi
        sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'
        exit 1 ;;
esac

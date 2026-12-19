#!/usr/bin/env bash
# Package the LAN WECHAT desktop client (Qt UI + local core daemon) as a .deb.
#
# This script packages already-built client artifacts under --dist. It does not
# compile anything and never touches the relay server.
#
# Package name : lanwechat
# Version      : project VERSION in client-qt/CMakeLists.txt (override --version)
# Architectures: x86_64 -> amd64, aarch64 -> arm64, loongarch64 -> loong64
#
# Layout "bundled" (when <dist>/lib + <dist>/plugins exist):
#   /opt/lanwechat/wechat-ui          Qt desktop client
#   /opt/lanwechat/wechat-core        local core daemon (client component)
#   /opt/lanwechat/lib/               bundled Qt/third-party runtime libraries
#   /opt/lanwechat/plugins/           bundled Qt plugins (platforms, IME, ...)
#   /opt/lanwechat/qml/               Qt Quick / QML modules (if present)
#   /opt/lanwechat/qt.conf            Qt runtime paths (if present)
#   /usr/bin/lanwechat                launcher entry (sets QT_PLUGIN_PATH/LD_LIBRARY_PATH)
#   /usr/share/applications/lanwechat.desktop
#   /usr/share/icons/hicolor/256x256/apps/lanwechat.png
#   /usr/share/doc/lanwechat/
#   Depends: libc6
#
# Layout "system" (distro-provided Qt6):
#   /usr/bin/wechat-ui, /usr/bin/wechat-core
#   /usr/share/applications/lanwechat.desktop
#   Depends: libc6, libstdc++6, libqt6core6, libqt6gui6, libqt6widgets6,
#            libqt6network6, libqt6qml6, libqt6quick6, libqt6quickcontrols2-6
#
# Maintainer scripts: deploy/deb/postinst, deploy/deb/postrm (generate desktop /
# icon caches; user data under ~/.local/share/lanwechat is preserved on removal).
set -euo pipefail

ROOT="${LANWECHAT_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")/.." && pwd)}"
PACKAGE="lanwechat"
PACKAGING_DIR="$ROOT/deploy/deb"

DIST=""
OUT=""
VERSION=""
ARCH_RAW="${ARCH:-$(uname -m)}"
MODE="auto"
MAINTAINER="${MAINTAINER:-LanWeChat Contributors <lwjyaohhxx@163.com>}"
STAGE=""
KEEP_STAGE=0

die() { echo "error: $*" >&2; exit 1; }

usage() {
    cat <<'EOF'
Usage: bash scripts/build-deb.sh [options]

Package an existing LAN WECHAT Linux client build into a .deb (client only).

Options:
  --dist DIR        Client dist directory
                    (default: dist/LanWeChat-linux-<x86_64|aarch64|loongarch64>)
  --output FILE     Output .deb path
                    (default: <dist>/LanWeChat_<version>_<amd64|arm64|loong64>.deb)
  --version VER     Package version
                    (default: VERSION from client-qt/CMakeLists.txt)
  --arch ARCH       x86_64|amd64, aarch64|arm64 or loongarch64|loong64
                    (default: uname -m)
  --mode MODE       auto (default) | bundled | system
                    bundled: install under /opt/lanwechat with dist/lib+plugins
                    system : install binaries in /usr/bin, depend on system Qt6
  --maintainer STR  Maintainer field
  --stage-dir DIR   Override the staging directory
  --keep-stage      Keep the staging directory after building
  -h, --help        Show this help
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --dist)       [[ $# -ge 2 ]] || die "--dist requires a path"; DIST="$2"; shift 2 ;;
        --output)     [[ $# -ge 2 ]] || die "--output requires a path"; OUT="$2"; shift 2 ;;
        --version)    [[ $# -ge 2 ]] || die "--version requires a value"; VERSION="$2"; shift 2 ;;
        --arch)       [[ $# -ge 2 ]] || die "--arch requires a value"; ARCH_RAW="$2"; shift 2 ;;
        --mode)       [[ $# -ge 2 ]] || die "--mode requires a value"; MODE="$2"; shift 2 ;;
        --maintainer) [[ $# -ge 2 ]] || die "--maintainer requires a value"; MAINTAINER="$2"; shift 2 ;;
        --stage-dir)  [[ $# -ge 2 ]] || die "--stage-dir requires a path"; STAGE="$2"; shift 2 ;;
        --keep-stage) KEEP_STAGE=1; shift ;;
        -h|--help)    usage; exit 0 ;;
        *)            die "unknown option: $1 (try --help)" ;;
    esac
done

case "$ARCH_RAW" in
    x86_64|amd64)     MACHINE="x86_64";      DEB_ARCH="amd64" ;;
    aarch64|arm64)    MACHINE="aarch64";     DEB_ARCH="arm64" ;;
    loongarch64|loong64) MACHINE="loongarch64"; DEB_ARCH="loong64" ;;
    *)                die "unsupported architecture: $ARCH_RAW (expected x86_64/amd64, aarch64/arm64 or loongarch64/loong64)" ;;
esac

detect_version() {
    local v=""
    v="$(sed -n 's/^project([^)]*VERSION[[:space:]]\{1,\}\([0-9][0-9A-Za-z.+~-]*\).*/\1/p' \
        "$ROOT/client-qt/CMakeLists.txt" | head -n1)"
    if [[ -z "$v" ]]; then
        v="$(sed -n 's/^version[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' \
            "$ROOT/Cargo.toml" | head -n1)"
    fi
    printf '%s' "${v:-0.1.0}"
}
VERSION="${VERSION:-$(detect_version)}"

DIST="${DIST:-$ROOT/dist/LanWeChat-linux-$MACHINE}"
[[ -d "$DIST" ]] || die "client dist directory not found: $DIST (run scripts/build-linux.sh --client-only first)"

for bin in wechat-ui wechat-core; do
    [[ -f "$DIST/$bin" ]] || die "missing client binary: $DIST/$bin"
    [[ -x "$DIST/$bin" ]] || die "client binary is not executable: $DIST/$bin"
done

if [[ "$MODE" == "auto" ]]; then
    if [[ -d "$DIST/lib" && -d "$DIST/plugins" ]]; then
        MODE="bundled"
    else
        MODE="system"
    fi
fi
case "$MODE" in
    bundled)
        [[ -d "$DIST/lib" ]] || die "bundled mode requires $DIST/lib"
        [[ -d "$DIST/plugins" ]] || die "bundled mode requires $DIST/plugins"
        [[ -f "$DIST/plugins/platforms/libqxcb.so" ]] \
            || die "bundled mode requires Qt xcb platform plugin: $DIST/plugins/platforms/libqxcb.so"
        ;;
    system) ;;
    *) die "invalid --mode '$MODE' (expected auto, bundled or system)" ;;
esac

for required in "$PACKAGING_DIR/control.in" "$PACKAGING_DIR/postinst" \
                "$PACKAGING_DIR/postrm" "$ROOT/deploy/icons/lanwechat.png"; do
    [[ -f "$required" ]] || die "missing packaging input: $required"
done

OUT="${OUT:-$DIST/LanWeChat_${VERSION}_${DEB_ARCH}.deb}"
CUSTOM_STAGE=0
if [[ -n "$STAGE" ]]; then
    CUSTOM_STAGE=1
else
    STAGE="$ROOT/dist/deb-${PACKAGE}-${DEB_ARCH}"
fi
rm -rf "$STAGE"
mkdir -p "$STAGE/DEBIAN"

install_file() {
    # install_file <src> <dst> [mode]
    local src="$1" dst="$2" mode="${3:-0644}"
    mkdir -p "$(dirname "$dst")"
    cp "$src" "$dst"
    chmod "$mode" "$dst"
}

if [[ "$MODE" == "bundled" ]]; then
    OPTDIR="$STAGE/opt/lanwechat"
    mkdir -p "$OPTDIR"
    install_file "$DIST/wechat-ui" "$OPTDIR/wechat-ui" 0755
    install_file "$DIST/wechat-core" "$OPTDIR/wechat-core" 0755
    # -d keeps symlinks, -R recurses, no timestamps preserved.
    cp -dR "$DIST/lib" "$OPTDIR/lib"
    cp -dR "$DIST/plugins" "$OPTDIR/plugins"
    # Qt Quick / QML applications also need the QML modules and qt.conf.
    if [[ -d "$DIST/qml" ]]; then
        cp -dR "$DIST/qml" "$OPTDIR/qml"
    fi
    if [[ -f "$DIST/qt.conf" ]]; then
        install_file "$DIST/qt.conf" "$OPTDIR/qt.conf" 0644
    fi
    install_file "$PACKAGING_DIR/lanwechat-launcher.sh" "$STAGE/usr/bin/lanwechat" 0755
    install_file "$PACKAGING_DIR/lanwechat.desktop" \
        "$STAGE/usr/share/applications/lanwechat.desktop" 0644
    DEB_DEPS="libc6"
    INSTALL_PATH="/opt/lanwechat"
    EXEC_PATH="/opt/lanwechat/wechat-ui (via /usr/bin/lanwechat)"
else
    install_file "$DIST/wechat-ui" "$STAGE/usr/bin/wechat-ui" 0755
    install_file "$DIST/wechat-core" "$STAGE/usr/bin/wechat-core" 0755
    install_file "$ROOT/deploy/lanwechat.desktop" \
        "$STAGE/usr/share/applications/lanwechat.desktop" 0644
    DEB_DEPS="libc6, libstdc++6, libqt6core6, libqt6gui6, libqt6widgets6, libqt6network6, libqt6qml6, libqt6quick6, libqt6quickcontrols2-6"
    INSTALL_PATH="/usr/bin"
    EXEC_PATH="/usr/bin/wechat-ui"
fi

install_file "$ROOT/deploy/icons/lanwechat.png" \
    "$STAGE/usr/share/icons/hicolor/256x256/apps/lanwechat.png" 0644

DOCDIR="$STAGE/usr/share/doc/$PACKAGE"
mkdir -p "$DOCDIR"
for doc in README.md ARCHITECTURE.md; do
    if [[ -f "$ROOT/$doc" ]]; then
        cp "$ROOT/$doc" "$DOCDIR/$doc"
        chmod 0644 "$DOCDIR/$doc"
    fi
done

for script in postinst postrm; do
    install_file "$PACKAGING_DIR/$script" "$STAGE/DEBIAN/$script" 0755
done

INSTALLED_SIZE="$(du -sk --exclude=DEBIAN "$STAGE" | cut -f1)"
sed -e "s|@PACKAGE@|$PACKAGE|g" \
    -e "s|@VERSION@|$VERSION|g" \
    -e "s|@ARCH@|$DEB_ARCH|g" \
    -e "s|@MAINTAINER@|$MAINTAINER|g" \
    -e "s|@INSTALLED_SIZE@|$INSTALLED_SIZE|g" \
    -e "s|@DEPENDS@|$DEB_DEPS|g" \
    "$PACKAGING_DIR/control.in" > "$STAGE/DEBIAN/control"
chmod 0644 "$STAGE/DEBIAN/control"

( cd "$STAGE" && find . -path ./DEBIAN -prune -o -type f -print \
    | sed 's|^\./||' | LC_ALL=C sort | xargs -r md5sum > DEBIAN/md5sums )
chmod 0644 "$STAGE/DEBIAN/md5sums"

mkdir -p "$(dirname "$OUT")"
TMP_OUT="$OUT.tmp.$$"
dpkg-deb --build --root-owner-group "$STAGE" "$TMP_OUT" >/dev/null
mv -f "$TMP_OUT" "$OUT"

if [[ "$CUSTOM_STAGE" -eq 0 && "$KEEP_STAGE" -eq 0 ]]; then
    rm -rf "$STAGE"
fi

echo "deb built: $OUT"
echo "  Package      : $PACKAGE"
echo "  Version      : $VERSION"
echo "  Architecture : $DEB_ARCH"
echo "  Depends      : $DEB_DEPS"
echo "  Layout       : $MODE"
echo "  Install path : $INSTALL_PATH"
echo "  Executable   : $EXEC_PATH"

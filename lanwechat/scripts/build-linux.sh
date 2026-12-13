#!/usr/bin/env bash
# Build LAN WECHAT (Qt client + Rust core/relay) on Linux.
# Target architectures: x86_64 (amd64) and aarch64 (arm64).
#
# Requirements (Ubuntu 22.04/24.04 baseline):
#   build-essential cmake pkg-config libgl1-mesa-dev libxkbcommon-dev \
#   qt6-base-dev qt6-base-dev-tools libqt6network6
#   rustup/cargo (1.80+)
# Optional: linuxdeploy + linuxdeploy-plugin-qt for AppImage, dpkg-deb.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="$(sed -n 's/^version[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' "$ROOT/Cargo.toml" | head -n1)"
VERSION="${VERSION:-0.1.0}"
ARCH="${ARCH:-$(uname -m)}"
case "$ARCH" in
  x86_64|amd64) DEB_ARCH=amd64 ;;
  aarch64|arm64) DEB_ARCH=arm64 ;;
  *) echo "unsupported arch: $ARCH" >&2; exit 1 ;;
esac

QT_PREFIX="${QTDIR:-${CMAKE_PREFIX_PATH:-}}"
CMAKE_QT_ARG=()
if [[ -n "$QT_PREFIX" ]]; then CMAKE_QT_ARG=(-DCMAKE_PREFIX_PATH="$QT_PREFIX"); fi

BUILD_DIR="$ROOT/client-qt/build-linux-$ARCH"
DIST="$ROOT/dist/LanWeChat-linux-$ARCH"

echo "==> cargo build ($ARCH)"
cd "$ROOT"
cargo build --release --locked -p core-daemon -p relay-server ${CARGO_FLAGS:-}

echo "==> cmake configure"
cmake -S client-qt -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  "${CMAKE_QT_ARG[@]}"
cmake --build "$BUILD_DIR" --config Release --target wechat-ui -j"$(nproc)"

UI_BIN="$BUILD_DIR/wechat-ui"
[[ -x "$UI_BIN" ]] || { echo "missing $UI_BIN" >&2; exit 1; }

rm -rf "$DIST"
mkdir -p "$DIST"
cp "$UI_BIN" "$DIST/wechat-ui"
cp "$ROOT/target/release/core-daemon" "$DIST/wechat-core"
cp "$ROOT/target/release/relay-server" "$DIST/wechat-server"
cp "$ROOT/deploy/icons/lanwechat.png" "$DIST/lanwechat.png"
cp "$ROOT/README.md" "$ROOT/ARCHITECTURE.md" "$ROOT/PROGRESS.md" "$DIST/" 2>/dev/null || true
strip "$DIST/wechat-ui" "$DIST/wechat-core" "$DIST/wechat-server" 2>/dev/null || true
cat > "$DIST/build-info.json" <<EOF
{"product":"LAN WECHAT","version":"$VERSION","arch":"$ARCH","built_at":"$(date -u +%Y-%m-%dT%H:%M:%SZ)"}
EOF

# ---- .deb: client ----
echo "==> .deb"
DEB_ROOT="$ROOT/dist/deb-lanwechat-$ARCH"
rm -rf "$DEB_ROOT"
mkdir -p "$DEB_ROOT/DEBIAN" \
         "$DEB_ROOT/usr/bin" \
         "$DEB_ROOT/usr/share/applications" \
         "$DEB_ROOT/usr/share/icons/hicolor/256x256/apps" \
         "$DEB_ROOT/usr/share/doc/lanwechat"
cp "$DIST/wechat-ui" "$DIST/wechat-core" "$DEB_ROOT/usr/bin/"
cp "$ROOT/deploy/lanwechat.desktop" "$DEB_ROOT/usr/share/applications/"
cp "$ROOT/deploy/icons/lanwechat.png" "$DEB_ROOT/usr/share/icons/hicolor/256x256/apps/"
cp "$ROOT/README.md" "$ROOT/ARCHITECTURE.md" "$DEB_ROOT/usr/share/doc/lanwechat/" 2>/dev/null || true
cat > "$DEB_ROOT/DEBIAN/control" <<EOF
Package: lanwechat
Version: $VERSION
Section: net
Priority: optional
Architecture: $DEB_ARCH
Maintainer: LanWeChat Contributors
Depends: libc6, libstdc++6, libqt6core6, libqt6gui6, libqt6widgets6, libqt6network6
Description: End-to-end encrypted LAN messenger (Qt client)
 LAN WECHAT is a peer-to-peer, end-to-end encrypted instant messenger for
 trusted local networks. This package contains the desktop client and its
 local core daemon.
EOF
dpkg-deb --build --root-owner-group "$DEB_ROOT" "$DIST/LanWeChat_${VERSION}_${DEB_ARCH}.deb"

# ---- server tarball + systemd ----
echo "==> server bundle"
SERVER_DIR="$ROOT/dist/wechat-server-$ARCH"
rm -rf "$SERVER_DIR"
mkdir -p "$SERVER_DIR"
cp "$ROOT/target/release/relay-server" "$SERVER_DIR/wechat-server"
cp "$ROOT/deploy/lanwechat-server.service" "$SERVER_DIR/"
tar -C "$SERVER_DIR" -czf "$DIST/wechat-server-$ARCH.tar.gz" .
rm -rf "$SERVER_DIR"

# ---- AppImage ----
APPDIR="$ROOT/dist/AppDir-$ARCH"
rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
cp "$DIST/wechat-ui" "$DIST/wechat-core" "$APPDIR/usr/bin/"
cp "$ROOT/deploy/lanwechat.desktop" "$APPDIR/usr/share/applications/"
cp "$ROOT/deploy/icons/lanwechat.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/"
if command -v linuxdeploy >/dev/null 2>&1; then
  export QMAKE="${QMAKE:-qmake6}"
  cd "$ROOT/dist"
  linuxdeploy --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/lanwechat.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/256x256/apps/lanwechat.png" \
    --executable "$APPDIR/usr/bin/wechat-ui" \
    --plugin qt --output appimage
  for f in LanWeChat*.AppImage; do [[ -e "$f" ]] && cp "$f" "$DIST/"; done
else
  echo "WARN: linuxdeploy not found; AppDir prepared at $APPDIR (no AppImage)." >&2
fi

echo ""
echo "Client dir : $DIST"
echo "Deb        : $DIST/LanWeChat_${VERSION}_${DEB_ARCH}.deb"
echo "Server tar : $DIST/wechat-server-$ARCH.tar.gz"

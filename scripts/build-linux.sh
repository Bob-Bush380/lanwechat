#!/usr/bin/env bash
# Build LAN WECHAT (Qt client + Rust core/relay) on Linux.
# Target architectures: x86_64 (amd64), aarch64 (arm64), loongarch64 (loong64).
#
# Requirements (Ubuntu 22.04/24.04 baseline):
#   build-essential cmake pkg-config libgl1-mesa-dev libxkbcommon-dev \
#   qt6-base-dev qt6-base-dev-tools libqt6network6 \
#   qt6-declarative-dev qt6-declarative-dev-tools \
#   qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-dialogs \
#   qml6-module-qtquick-window qml6-module-qtquick-layouts qml6-module-qtqml \
#   qml6-module-qtqml-models qml6-module-qtqml-workerscript
#   rustup/cargo (1.80+)
# Optional: linuxdeploy + linuxdeploy-plugin-qt for AppImage, dpkg-deb.
#
# Usage:
#   bash scripts/build-linux.sh [--client-only]
#     --client-only  Build/package the desktop client only; skip relay-server
#                    compilation and the server tarball.
set -euo pipefail

CLIENT_ONLY=0
for arg in "$@"; do
  case "$arg" in
    --client-only) CLIENT_ONLY=1 ;;
    -h|--help)
      echo "Usage: bash scripts/build-linux.sh [--client-only]"
      exit 0 ;;
    *) echo "unknown argument: $arg" >&2; exit 2 ;;
  esac
done

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="$(sed -n 's/^version[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' "$ROOT/Cargo.toml" | head -n1)"
VERSION="${VERSION:-0.1.0}"
# Client package version comes from the Qt client's own CMake project version.
CLIENT_VERSION="$(sed -n 's/^project([^)]*VERSION[[:space:]]\{1,\}\([0-9][0-9A-Za-z.+~-]*\).*/\1/p' "$ROOT/client-qt/CMakeLists.txt" | head -n1)"
CLIENT_VERSION="${CLIENT_VERSION:-$VERSION}"
ARCH="${ARCH:-$(uname -m)}"
case "$ARCH" in
  x86_64|amd64) DEB_ARCH=amd64 ;;
  aarch64|arm64) DEB_ARCH=arm64 ;;
  loongarch64|loong64) DEB_ARCH=loong64 ;;
  *) echo "unsupported arch: $ARCH" >&2; exit 1 ;;
esac

QT_PREFIX="${QTDIR:-${CMAKE_PREFIX_PATH:-}}"
CMAKE_QT_ARG=()
if [[ -n "$QT_PREFIX" ]]; then CMAKE_QT_ARG=(-DCMAKE_PREFIX_PATH="$QT_PREFIX"); fi

# When Qt lives in a user-level prefix (not /usr), bundle its runtime into the
# package so the .deb does not require system Qt6 packages to be installed.
BUNDLE_QT=0
if [[ -n "$QT_PREFIX" && "$QT_PREFIX" != "/usr" && "$QT_PREFIX" != "/usr/local" \
      && -f "$QT_PREFIX/lib/libQt6Core.so.6" ]]; then
  BUNDLE_QT=1
fi
PYTHON="${PYTHON:-python3}"

BUILD_DIR="$ROOT/client-qt/build-linux-$ARCH"
DIST="$ROOT/dist/LanWeChat-linux-$ARCH"

echo "==> cargo build ($ARCH)"
cd "$ROOT"
if [[ "$CLIENT_ONLY" -eq 1 ]]; then
  cargo build --release --locked -p core-daemon ${CARGO_FLAGS:-}
else
  cargo build --release --locked -p core-daemon -p relay-server ${CARGO_FLAGS:-}
fi

echo "==> cmake configure"
cmake -S client-qt -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DCMAKE_BUILD_RPATH='$ORIGIN/lib' \
  -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON \
  -DCMAKE_INSTALL_RPATH='$ORIGIN/lib' \
  "${CMAKE_QT_ARG[@]}"
cmake --build "$BUILD_DIR" --config Release --target wechat-ui -j"$(nproc)"

UI_BIN="$BUILD_DIR/wechat-ui"
[[ -x "$UI_BIN" ]] || { echo "missing $UI_BIN" >&2; exit 1; }

rm -rf "$DIST"
mkdir -p "$DIST"
cp "$UI_BIN" "$DIST/wechat-ui"
cp "$ROOT/target/release/core-daemon" "$DIST/wechat-core"
if [[ "$CLIENT_ONLY" -eq 0 ]]; then
  cp "$ROOT/target/release/relay-server" "$DIST/wechat-server"
fi
cp "$ROOT/deploy/icons/lanwechat.png" "$DIST/lanwechat.png"
cp "$ROOT/README.md" "$ROOT/ARCHITECTURE.md" "$ROOT/PROGRESS.md" "$DIST/" 2>/dev/null || true
strip "$DIST/wechat-ui" "$DIST/wechat-core" 2>/dev/null || true
if [[ "$CLIENT_ONLY" -eq 0 ]]; then
  strip "$DIST/wechat-server" 2>/dev/null || true
fi
cat > "$DIST/build-info.json" <<EOF
{"product":"LAN WECHAT","version":"$VERSION","arch":"$ARCH","built_at":"$(date -u +%Y-%m-%dT%H:%M:%SZ)"}
EOF

if [[ "$BUNDLE_QT" -eq 1 ]]; then
  echo "==> bundling Qt runtime from $QT_PREFIX"
  "$PYTHON" "$ROOT/scripts/bundle-qt-runtime.py" --dist "$DIST" --qt-prefix "$QT_PREFIX"
  # CMake appends the build machine's absolute Qt lib path to RPATH. Rewrite
  # both binaries to use only the bundled relative lib dir so the package is
  # portable. Use --force-rpath so indirect deps resolve through DT_RPATH.
  if command -v patchelf >/dev/null 2>&1; then
    for BIN in wechat-ui wechat-core; do
      [[ -f "$DIST/$BIN" ]] && patchelf --force-rpath --set-rpath '$ORIGIN/lib' "$DIST/$BIN"
    done
  fi
fi

# ---- .deb: client (metadata/layout live in deploy/deb + scripts/build-deb.sh) ----
echo "==> .deb"
if [[ "$BUNDLE_QT" -eq 1 ]]; then
  DEB_MODE="bundled"
else
  DEB_MODE="system"
fi
DEB_FILE="$DIST/LanWeChat_${CLIENT_VERSION}_${DEB_ARCH}.deb"
bash "$ROOT/scripts/build-deb.sh" \
  --dist "$DIST" \
  --version "$CLIENT_VERSION" \
  --arch "$DEB_ARCH" \
  --mode "$DEB_MODE" \
  --output "$DEB_FILE"

# ---- server tarball + systemd ----
if [[ "$CLIENT_ONLY" -eq 0 ]]; then
  echo "==> server bundle"
  SERVER_DIR="$ROOT/dist/wechat-server-$ARCH"
  rm -rf "$SERVER_DIR"
  mkdir -p "$SERVER_DIR"
  cp "$ROOT/target/release/relay-server" "$SERVER_DIR/wechat-server"
  cp "$ROOT/deploy/lanwechat-server.service" "$SERVER_DIR/"
  tar -C "$SERVER_DIR" -czf "$DIST/wechat-server-$ARCH.tar.gz" .
  rm -rf "$SERVER_DIR"
else
  echo "==> server bundle skipped (--client-only)"
fi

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
echo "Deb        : $DEB_FILE"
if [[ "$CLIENT_ONLY" -eq 1 ]]; then
  echo "Server tar : skipped (--client-only)"
else
  echo "Server tar : $DIST/wechat-server-$ARCH.tar.gz"
fi

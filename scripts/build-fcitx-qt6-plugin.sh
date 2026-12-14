#!/usr/bin/env bash
# Build the fcitx4 Qt6 platform input context plugin and vendor it into
# deploy/plugins/platforminputcontexts/ so bundle-qt-runtime.py ships it.
#
# Why: the conda-forge Qt6 build only ships ibus/compose input method plugins.
# Kylin/UKUI uses fcitx4 and Qt6 cannot load the system's Qt5 fcitx plugin, so
# a Qt6 build of fcitx-qt5's platforminputcontext plugin is required.
#
# Requirements: Qt6 (with private headers), xkbcommon, a C++17 compiler,
# patchelf, curl, tar.
#
# Usage:
#   QTDIR=/path/to/qt6 bash scripts/build-fcitx-qt6-plugin.sh
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QT_PREFIX="${QTDIR:-${CMAKE_PREFIX_PATH:-}}"
if [[ -z "$QT_PREFIX" ]]; then
  echo "QTDIR or CMAKE_PREFIX_PATH must point to the Qt6 prefix" >&2
  exit 1
fi
QMAKE="${QMAKE:-$QT_PREFIX/bin/qmake6}"
QT_VERSION="$("$QMAKE" -query QT_VERSION)"
QT_INCLUDE="$QT_PREFIX/include/qt6"

WORK="${FCITX_QT5_WORK:-$ROOT/.fcitx-qt6-build}"
SRC="$WORK/fcitx-qt5"
BUILD="$WORK/build"
PLUGIN_OUT="$ROOT/deploy/plugins/platforminputcontexts/libfcitxplatforminputcontextplugin-qt6.so"

mkdir -p "$WORK"
if [[ ! -d "$SRC/qt6/platforminputcontext" ]]; then
  curl -fL --retry 2 --max-time 180 -o "$WORK/fcitx-qt5.tar.gz" \
    https://codeload.github.com/fcitx/fcitx-qt5/tar.gz/refs/heads/master
  mkdir -p "$SRC"
  tar -xzmf "$WORK/fcitx-qt5.tar.gz" -C "$SRC" --strip-components=1
fi

# moc in recent Qt6 requires the IID as a string literal.
sed -i 's/IID QPlatformInputContextFactoryInterface_iid/IID "org.qt-project.Qt.QPlatformInputContextFactoryInterface.5.1"/' \
  "$SRC/qt5/platforminputcontext/main.h"

mkdir -p "$BUILD"
cat > "$BUILD/CMakeLists.txt" <<EOF
cmake_minimum_required(VERSION 3.16)
project(fcitx-qt6-plugin LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
list(APPEND CMAKE_PREFIX_PATH "$QT_PREFIX")
find_package(Qt6 REQUIRED COMPONENTS Core Gui DBus)
set(SRC_DIR "$SRC/qt6/platforminputcontext")
set(plugin_SRCS
    "\${SRC_DIR}/fcitxinputcontextproxy.cpp"
    "\${SRC_DIR}/fcitxqtdbustypes.cpp"
    "\${SRC_DIR}/fcitxwatcher.cpp"
    "\${SRC_DIR}/qfcitxplatforminputcontext.cpp"
    "\${SRC_DIR}/main.cpp"
    "\${SRC_DIR}/qtkey.cpp"
)
foreach(xml org.fcitx.Fcitx.InputContext.xml org.fcitx.Fcitx.InputContext1.xml
             org.fcitx.Fcitx.InputMethod.xml org.fcitx.Fcitx.InputMethod1.xml)
    set_source_files_properties("\${SRC_DIR}/\${xml}" PROPERTIES INCLUDE fcitxqtdbustypes.h)
endforeach()
qt6_add_dbus_interface(plugin_SRCS "\${SRC_DIR}/org.fcitx.Fcitx.InputContext.xml" inputcontextproxy)
qt6_add_dbus_interface(plugin_SRCS "\${SRC_DIR}/org.fcitx.Fcitx.InputContext1.xml" inputcontext1proxy)
qt6_add_dbus_interface(plugin_SRCS "\${SRC_DIR}/org.fcitx.Fcitx.InputMethod.xml" inputmethodproxy)
qt6_add_dbus_interface(plugin_SRCS "\${SRC_DIR}/org.fcitx.Fcitx.InputMethod1.xml" inputmethod1proxy)
add_library(fcitxplatforminputcontextplugin-qt6 MODULE \${plugin_SRCS})
set_target_properties(fcitxplatforminputcontextplugin-qt6 PROPERTIES
    AUTOMOC TRUE
    COMPILE_FLAGS "-fvisibility=hidden"
    LINK_FLAGS "-Wl,--no-undefined"
    PREFIX "lib"
    OUTPUT_NAME "fcitxplatforminputcontextplugin-qt6")
target_include_directories(fcitxplatforminputcontextplugin-qt6 PRIVATE
    "\${CMAKE_CURRENT_BINARY_DIR}" "\${SRC_DIR}" "$QT_PREFIX/include"
    "$QT_INCLUDE/QtGui/$QT_VERSION" "$QT_INCLUDE/QtGui/$QT_VERSION/QtGui"
    "$QT_INCLUDE/QtCore/$QT_VERSION" "$QT_INCLUDE/QtCore/$QT_VERSION/QtCore")
target_link_libraries(fcitxplatforminputcontextplugin-qt6 PRIVATE
    Qt6::Core Qt6::Gui Qt6::DBus "$QT_PREFIX/lib/libxkbcommon.so")
EOF

cmake -S "$BUILD" -B "$BUILD/out" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER="${CXX:-$QT_PREFIX/bin/x86_64-conda-linux-gnu-c++}" \
  -DCMAKE_PREFIX_PATH="$QT_PREFIX"
cmake --build "$BUILD/out" -j"$(nproc)"

SO="$BUILD/out/libfcitxplatforminputcontextplugin-qt6.so"
mkdir -p "$(dirname "$PLUGIN_OUT")"
cp "$SO" "$PLUGIN_OUT"
# The plugin lives in plugins/platforminputcontexts/, libraries in lib/.
patchelf --force-rpath --set-rpath '$ORIGIN/../../lib' "$PLUGIN_OUT"
echo "Vendored: $PLUGIN_OUT"

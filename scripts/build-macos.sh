#!/usr/bin/env bash
#-----------------------------------------------------------#
# Builds, tests and zips the macOS plugin. hidapi is built  #
# from source and linked in statically, because OpenRGB.app #
# doesn't provide it to plugins. Works on Intel and Apple   #
# Silicon hosts; a build for the other architecture is not  #
# tested.                                                   #
#                                                           #
# Usage: scripts/build-macos.sh <x86_64|arm64> <name> <Qt>  #
#   <Qt> is the Qt 6 prefix, e.g. ~/Qt/6.8.3/macos          #
#   Writes dist/<name>.zip                                  #
#                                                           #
#   SPDX-License-Identifier: GPL-2.0-or-later               #
#-----------------------------------------------------------#
set -euo pipefail

ARCH="$1"
NAME="$2"
QT_DIR="$3"
BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR="build/ci-macos-$ARCH"
HIDAPI_VERSION="hidapi-0.15.0"

export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-12.0}"

command -v cmake >/dev/null || brew install cmake

#-----------------------------------------------------------#
# Static hidapi                                             #
#-----------------------------------------------------------#
if [ ! -d "$BUILD_DIR/hidapi-src" ]; then
    git clone --depth 1 --branch "$HIDAPI_VERSION" https://github.com/libusb/hidapi.git "$BUILD_DIR/hidapi-src"
fi

cmake -S "$BUILD_DIR/hidapi-src" -B "$BUILD_DIR/hidapi-build" \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=OFF \
    -DCMAKE_OSX_ARCHITECTURES="$ARCH" \
    -DCMAKE_INSTALL_PREFIX="$PWD/$BUILD_DIR/hidapi-install"
cmake --build "$BUILD_DIR/hidapi-build" --parallel
cmake --install "$BUILD_DIR/hidapi-build"

#-----------------------------------------------------------#
# Plugin                                                    #
#-----------------------------------------------------------#
cmake -S . -B "$BUILD_DIR/plugin" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_OSX_ARCHITECTURES="$ARCH" \
    -DCMAKE_PREFIX_PATH="$QT_DIR;$PWD/$BUILD_DIR/hidapi-install" \
    -DSIGNALRGB_QMK_BUILD_TESTS=ON
cmake --build "$BUILD_DIR/plugin" --parallel

if [ "$(uname -m)" = "$ARCH" ]; then
    ctest --test-dir "$BUILD_DIR/plugin" --output-on-failure
else
    echo "Cross build for $ARCH on $(uname -m): tests not run"
fi

PLUGIN="$BUILD_DIR/plugin/AnOpenRGBSignalRGBQMKPlugin.dylib"

codesign --force --sign - "$PLUGIN"
otool -L "$PLUGIN"
lipo -info "$PLUGIN"

#-----------------------------------------------------------#
# Package                                                   #
#-----------------------------------------------------------#
mkdir -p "package/$NAME" dist
cp "$PLUGIN" LICENSE README.md README.zh-CN.md "package/$NAME/"
(cd "package/$NAME" && zip -r "../../dist/$NAME.zip" .)

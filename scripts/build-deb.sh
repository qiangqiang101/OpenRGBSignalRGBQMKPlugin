#!/usr/bin/env bash
#-----------------------------------------------------------#
# Builds, tests and packages the plugin as a .deb.          #
# Run as root from the repository root inside a Debian      #
# container (bookworm, trixie) of the target architecture.  #
#                                                           #
# Usage: scripts/build-deb.sh <deb name> [tarball name]     #
#   Writes dist/<deb name>.deb, and dist/<tarball name>     #
#   .tar.gz with the bare .so if a tarball name is given.   #
#                                                           #
#   SPDX-License-Identifier: GPL-2.0-or-later               #
#-----------------------------------------------------------#
set -euo pipefail

DEB_NAME="$1"
SO_NAME="${2:-}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR="build/ci-deb"

export DEBIAN_FRONTEND=noninteractive

apt-get update
apt-get install -y --no-install-recommends \
    build-essential ca-certificates cmake dpkg-dev file pkg-config \
    qt6-base-dev libgl1-mesa-dev libhidapi-dev

version="$(bash scripts/package-version.sh)"

cmake -S . -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DSIGNALRGB_QMK_BUILD_TESTS=ON \
    ${version:+-DSIGNALRGB_QMK_PACKAGE_VERSION=$version}

cmake --build "$BUILD_DIR" --parallel "$(nproc)"
ctest --test-dir "$BUILD_DIR" --output-on-failure

(cd "$BUILD_DIR" && cpack -G DEB)

mkdir -p dist
mv "$BUILD_DIR"/*.deb "dist/$DEB_NAME.deb"
dpkg-deb --info     "dist/$DEB_NAME.deb"
dpkg-deb --contents "dist/$DEB_NAME.deb"

if [ -n "$SO_NAME" ]; then
    mkdir -p "package/$SO_NAME"
    cp "$BUILD_DIR/AnOpenRGBSignalRGBQMKPlugin.so" LICENSE README.md README.zh-CN.md "package/$SO_NAME/"
    tar -C "package/$SO_NAME" -czf "dist/$SO_NAME.tar.gz" .
fi

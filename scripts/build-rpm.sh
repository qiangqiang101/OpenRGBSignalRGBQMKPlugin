#!/usr/bin/env bash
#-----------------------------------------------------------#
# Builds, tests and packages the plugin as an .rpm.         #
# Run as root from the repository root inside a Fedora      #
# container (e.g. fedora:44).                               #
#                                                           #
# Usage: scripts/build-rpm.sh <rpm name>                    #
#   Writes dist/<rpm name>.rpm                              #
#                                                           #
#   SPDX-License-Identifier: GPL-2.0-or-later               #
#-----------------------------------------------------------#
set -euo pipefail

RPM_NAME="$1"
BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR="build/ci-rpm"

dnf install -y gcc-c++ cmake make pkgconf-pkg-config qt6-qtbase-devel hidapi-devel rpm-build

version="$(bash scripts/package-version.sh)"

cmake -S . -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DSIGNALRGB_QMK_BUILD_TESTS=ON \
    ${version:+-DSIGNALRGB_QMK_PACKAGE_VERSION=$version}

cmake --build "$BUILD_DIR" --parallel "$(nproc)"
ctest --test-dir "$BUILD_DIR" --output-on-failure

(cd "$BUILD_DIR" && cpack -G RPM)

mkdir -p dist
mv "$BUILD_DIR"/*.rpm "dist/$RPM_NAME.rpm"
rpm -qip "dist/$RPM_NAME.rpm"
rpm -qlp "dist/$RPM_NAME.rpm"
rpm -qRp "dist/$RPM_NAME.rpm"

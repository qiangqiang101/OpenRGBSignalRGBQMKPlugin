#!/usr/bin/env bash
#-----------------------------------------------------------#
# Builds the Flatpak extension for Flathub's OpenRGB and    #
# bundles it. Run from the repository root in a privileged  #
# ghcr.io/flathub-infra/flatpak-github-actions:kde-6.10     #
# container of the target architecture.                     #
#                                                           #
# Usage: scripts/build-flatpak.sh <x86_64|aarch64> <name>   #
#   Writes dist/<name>.flatpak                              #
#                                                           #
#   SPDX-License-Identifier: GPL-2.0-or-later               #
#-----------------------------------------------------------#
set -euo pipefail

ARCH="$1"
NAME="$2"
EXTENSION_ID="org.openrgb.OpenRGB.Plugin.SignalRGBQMK"

flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo

flatpak-builder --user --install-deps-from=flathub --disable-rofiles-fuse --force-clean \
    --arch="$ARCH" --repo=repo build-flatpak "flatpak/$EXTENSION_ID.yml"

find build-flatpak/files -maxdepth 2

mkdir -p dist
flatpak build-bundle --runtime --arch="$ARCH" repo "dist/$NAME.flatpak" "$EXTENSION_ID" 5

#!/usr/bin/env bash
#-----------------------------------------------------------#
# Prints the package version for the current CI build: the  #
# release tag without its leading "v" (v1.0.1 -> 1.0.1), or #
# nothing if this isn't a release build or the tag isn't a  #
# version. CMake then falls back to the project version.    #
#                                                           #
#   SPDX-License-Identifier: GPL-2.0-or-later               #
#-----------------------------------------------------------#
tag="${RELEASE_TAG:-${CI_COMMIT_TAG:-}}"
version="$(printf '%s' "$tag" | sed -E 's/^[vV]//')"

if printf '%s' "$version" | grep -Eq '^[0-9][0-9A-Za-z.+~]*$'; then
    printf '%s' "$version"
fi

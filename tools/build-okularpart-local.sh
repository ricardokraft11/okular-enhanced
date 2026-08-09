#!/bin/sh
# SPDX-FileCopyrightText: 2026 Ricardo CSC
# SPDX-License-Identifier: GPL-2.0-or-later

set -eu

root_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir=${OKULAR_BUILD_DIR:-/tmp/okular-build-preserve-20260505}
generator=${OKULAR_CMAKE_GENERATOR:-Ninja}
jobs=${JOBS:-$(nproc)}
force_optional=${FORCE_NOT_REQUIRED_DEPENDENCIES:-KF6DocTools}

cmake -S "$root_dir" -B "$build_dir" -G "$generator" \
    -DBUILD_TESTING=ON \
    -DFORCE_NOT_REQUIRED_DEPENDENCIES="$force_optional" \
    "$@"

# shellcheck disable=SC2086
cmake --build "$build_dir" --target ${OKULAR_BUILD_TARGETS:-okularpart pdfeditmodeltest aicontexttest} -j "$jobs"

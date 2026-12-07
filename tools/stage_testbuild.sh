#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Stage a test / release build WITH its source (sharedtools\source_code.txt): every build that reaches the test PC
# carries the exact source of the commit it was built from.
#
#   tools/stage_testbuild.sh <build id> [--no-build] [--no-bundle]
#
# Refuses a dirty working tree (the zip is made from the commit, so it must match the DLL). Builds (./build.sh) unless
# --no-build, then writes /mnt/user-data/outputs/<build id>/:
#     version.dll  version.pdb  openxr_loader.dll
#     src/davgvr_src_<build id>_<commit>.zip         git archive of HEAD
#     src/davgvr_history_<build id>_<commit>.bundle  git bundle --all (skip with --no-bundle; the last build of a
#                                                    session must have one)
# Then commit that folder to D:\vrconversions\dragonageveilgard\builds\<build id>\ (new staging path per build) and
# check the sizes of builds\<build id>\src on the PC before calling the build ready.
set -euo pipefail
cd "$(dirname "$0")/.."
id="${1:?usage: tools/stage_testbuild.sh <build id> [--no-build] [--no-bundle]}"; shift
build=1; bundle=1
for a in "$@"; do case "$a" in --no-build) build=0;; --no-bundle) bundle=0;; *) echo "unknown option $a" >&2; exit 2;; esac; done
if [ -n "$(git status --porcelain)" ]; then
    echo "refusing: the working tree is not clean - commit first (the source zip is made from the commit)" >&2
    git status --short >&2; exit 1
fi
c=$(git rev-parse --short HEAD)
[ "$build" = 1 ] && ./build.sh
o=/mnt/user-data/outputs/$id
rm -rf "$o"; mkdir -p "$o/src"
cp dist/version.dll dist/version.pdb dist/openxr_loader.dll "$o/"
git archive --format=zip -o "$o/src/davgvr_src_${id}_$c.zip" HEAD
[ "$bundle" = 1 ] && git bundle create "$o/src/davgvr_history_${id}_$c.bundle" --all
echo "staged $id at commit $c:"
ls -la "$o" "$o/src"

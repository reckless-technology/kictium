#!/usr/bin/env bash
#
# This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
# Copyright Reckless Technology.
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, version 3 of the License.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
#
# SPDX-License-Identifier: GPL-3.0-only
#
# The Linux packages held to a clean ubuntu:24.04 container: nothing is installed on the machine that runs this.
#
#   packaging/linux/test-debs.sh [--quick | --prove] <deb>...
#
# Give the program package alone or with any of the others; without kictium-demos a demo of the checkout stands in. In
# full mode KiCad's own packages, from KiCad's archive, are then installed beside it (test-in-container.sh names the
# version). --prove breaks what the checks look for and holds each to fail (test-debs-selftest.sh).
#
# --quick stops after the static and dependency checks, without starting any program. The container is on Docker's
# default network (for apt), is limited like a build (TEST_CPUS, TEST_MEMORY) and is removed when the script ends.
set -euo pipefail

usage() { echo "usage: test-debs.sh [--quick | --prove] <deb>..." >&2; exit 2; }
mode=full
case "${1:-}" in
--quick) mode=quick; shift ;;
--prove) mode=prove; shift ;;
esac
[ $# -ge 1 ] || usage
command -v docker > /dev/null || { echo "test-debs.sh: docker is not on the PATH" >&2; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
image=${TEST_IMAGE:-ubuntu:24.04}
work=$(mktemp -d "${TMPDIR:-/tmp}/kictium-deb-test.XXXXXX")
name=kictium-deb-test-$$
cleanup() { docker rm -f "$name" > /dev/null 2>&1 || true; rm -rf "$work"; }
trap cleanup EXIT
trap 'exit 130' INT TERM
for deb in "$@"; do
    [ -f "$deb" ] || { echo "test-debs.sh: $deb is not a file" >&2; exit 2; }
    cp --reflink=auto "$deb" "$work/"
done
chmod 0755 "$work"
docker run --name "$name" --cpus "${TEST_CPUS:-4}" --memory "${TEST_MEMORY:-8g}" \
    -v "$work:/debs:ro" -v "$root/packaging:/repo/packaging:ro" -v "$root/tools/reckless:/repo/tools/reckless:ro" \
    -v "$root/demos/pic_programmer:/repo/demos/pic_programmer:ro" \
    -v "$root/cmake/KiCadVersion.cmake:/repo/cmake/KiCadVersion.cmake:ro" \
    "$image" bash /repo/packaging/linux/test-in-container.sh "$mode"

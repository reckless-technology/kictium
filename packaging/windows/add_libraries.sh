#!/bin/bash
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
# KiCad's stock symbols, footprints, templates and 3D models, at the commits in ../libraries.pins, into the staged
# folder's share/kictium, where the program looks for them.  Run with Git's bash on Windows, in the MSVC environment.
#
#   packaging/windows/add_libraries.sh --stage <folder> --cache <directory> --work <directory> [--jobs <n>]
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
stage='' cache='' work=''
jobs=4
export jobs # read by library-functions.sh
while [ $# -gt 0 ]; do
    case "$1" in
    --stage) stage=$2; shift 2 ;;
    --cache) cache=$2; shift 2 ;;
    --work) work=$2; shift 2 ;;
    --jobs) jobs=$2; shift 2 ;;
    *) sed -n '/^# KiCad/,/--jobs <n>\]$/p' "$0" >&2; exit 2 ;;
    esac
done
[ -d "$stage" ] && [ -n "$cache" ] && [ -n "$work" ] || {
    echo "add_libraries.sh: --stage, --cache and --work are needed" >&2
    exit 2
}

mkdir -p "$cache" "$work"
. "$here/../library-functions.sh"
export CMAKE_GENERATOR=Ninja

documents=$stage/share/doc/kictium/libraries
mkdir -p "$documents"
for name in kicad-symbols kicad-footprints kicad-templates kicad-packages3D; do
    echo "add_libraries.sh: $name at $(pinned "$name")"
    install_library "$name" "" "$stage" share/kictium
    git -C "$cache/$name.git" show "$(pinned "$name"):LICENSE.md" > "$documents/LICENSE-$name.md"
done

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
# KiCad's stock libraries at the commits in libraries.pins, for the Linux packages and the macOS disk image alike. To
# be sourced, with these set:
#
#   cache   where the repositories are kept, shallow, once per commit
#   work    an empty directory for sources, build trees and logs
#   jobs    the number of build jobs

# shellcheck disable=SC2154  # cache, work and jobs are the caller's
pins=$(dirname "${BASH_SOURCE[0]}")/libraries.pins

pinned() { awk -v name="$1" '$1 == name {print $2}' "$pins"; }

# Fetches a library's pinned commit into the cache, unpacks it and installs it by its own CMake rules, with
# CMAKE_INSTALL_PREFIX <prefix> and KICAD_DATA <data>, under <destdir> when that is not empty.
install_library() { # <repository> <destdir> <prefix> <data>
    local name=$1 destdir=$2 prefix=$3 data=$4 commit repository
    commit=$(pinned "$name")
    [[ "$commit" =~ ^[0-9a-f]{40}$ ]] || { echo "libraries.pins: no commit for $name" >&2; exit 1; }
    repository=$cache/$name.git
    [ -d "$repository" ] || git init -q --bare "$repository"
    if ! git -C "$repository" cat-file -e "$commit^{commit}" 2> /dev/null; then
        git -C "$repository" fetch -q --depth 1 "https://gitlab.com/kicad/libraries/$name.git" "$commit"
    fi
    mkdir -p "$work/source/$name"
    git -C "$repository" archive "$commit" | tar -x -C "$work/source/$name"
    cmake -S "$work/source/$name" -B "$work/build/$name" -DCMAKE_INSTALL_PREFIX="$prefix" \
        -DKICAD_DATA:STRING="$data" > "$work/$name.log"
    cmake --build "$work/build/$name" --parallel "$jobs" >> "$work/$name.log"
    DESTDIR="$destdir" cmake --install "$work/build/$name" >> "$work/$name.log"
    rm -rf "$work/source/$name" "$work/build/$name"
}

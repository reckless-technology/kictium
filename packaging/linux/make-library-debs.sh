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
# Makes kictium-libraries (symbols, footprints and templates) and kictium-3dmodels from KiCad's own library
# repositories at the commits in libraries.pins. make-debs.sh runs it; it needs no build of the program.
#
#   packaging/linux/make-library-debs.sh --version <version> --out <dir> [--jobs <n>]
#
# The repositories are fetched shallow, once per commit, into KICTIUM_LIBRARY_CACHE (default
# ~/.cache/kictium/libraries), outside the source tree. Each library is installed by its own CMake rules, as KiCad's
# packagers do (which packs each symbol library into one file), under share/kictium.
set -euo pipefail
umask 022

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
version=
out=
jobs=$(nproc)
while [ $# -gt 0 ]; do
    case "$1" in
    --version) version=$2; shift 2 ;;
    --out) out=$2; shift 2 ;;
    --jobs) jobs=$2; shift 2 ;;
    *) sed -n '/^# Makes/,/under share\/kictium\.$/p' "$0" >&2; exit 2 ;;
    esac
done
[ -n "$version" ] && [ -n "$out" ] || { echo "make-library-debs.sh: --version and --out are needed" >&2; exit 2; }
for tool in cmake git dpkg-deb python3; do
    command -v "$tool" > /dev/null || { echo "make-library-debs.sh: $tool is not on the PATH" >&2; exit 1; }
done
. "$here/deb-functions.sh"
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(git -C "$root" log -1 --format=%ct 2> /dev/null || date +%s)}
cache=${KICTIUM_LIBRARY_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/kictium/libraries}
mkdir -p "$out" "$cache"
out=$(cd "$out" && pwd)
# The stage and the unpacked sources are several gigabytes: beside the packages, not in TMPDIR.
work=$(mktemp -d "$out/library-stage.XXXXXX")
trap 'rm -rf "$work"' EXIT
chmod 0755 "$work"

pinned() { awk -v name="$1" '$1 == name {print $2}' "$here/libraries.pins"; }

# Fetches a library's pinned commit into the cache, unpacks it and installs it into <stage> under usr/share/kictium.
install_library() { # <repository> <stage>
    local name=$1 stage=$2 commit repository
    commit=$(pinned "$name")
    [[ "$commit" =~ ^[0-9a-f]{40}$ ]] || { echo "make-library-debs.sh: no commit for $name" >&2; exit 1; }
    repository=$cache/$name.git
    [ -d "$repository" ] || git init -q --bare "$repository"
    if ! git -C "$repository" cat-file -e "$commit^{commit}" 2> /dev/null; then
        git -C "$repository" fetch -q --depth 1 "https://gitlab.com/kicad/libraries/$name.git" "$commit"
    fi
    mkdir -p "$work/source/$name"
    git -C "$repository" archive "$commit" | tar -x -C "$work/source/$name"
    cmake -S "$work/source/$name" -B "$work/build/$name" -DCMAKE_INSTALL_PREFIX=/usr \
        -DKICAD_DATA:STRING=share/kictium > "$work/$name.log"
    cmake --build "$work/build/$name" --parallel "$jobs" >> "$work/$name.log"
    DESTDIR="$stage" cmake --install "$work/build/$name" >> "$work/$name.log"
    rm -rf "$work/source/$name" "$work/build/$name"
}

# The notice, the license text, and each repository's own statement of the license and its exception.
add_documents() { # <stage> <package> <repository>...
    local stage=$1 package=$2 documents name
    shift 2
    documents=$stage/usr/share/doc/$package
    mkdir -p "$documents"
    install -m 0644 "$root/resources/reckless/LIBRARIES-NOTICE.txt" "$root/LICENSE.CC-BY-SA-4.0" "$documents/"
    for name in "$@"; do
        git -C "$cache/$name.git" show "$(pinned "$name"):LICENSE.md" > "$documents/LICENSE-$name.md"
    done
    {
        printf 'Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/\n'
        printf 'Upstream-Name: KiCad libraries\n\nFiles: *\nCopyright: the KiCad library team and contributors\n'
        printf 'License: CC-BY-SA-4.0 with the KiCad libraries exception\n'
        printf ' See LIBRARIES-NOTICE.txt and LICENSE.CC-BY-SA-4.0 in this directory. Made from\n'
        for name in "$@"; do
            printf ' https://gitlab.com/kicad/libraries/%s at %s\n' "$name" "$(pinned "$name")"
        done
    } > "$documents/copyright"
}

stage=$work/kictium-libraries
for name in kicad-symbols kicad-footprints kicad-templates; do install_library "$name" "$stage"; done
add_documents "$stage" kictium-libraries kicad-symbols kicad-footprints kicad-templates
normalize_modes "$stage"
write_control "$stage" kictium-libraries all <<CONTROL
Suggests: kictium-3dmodels
Description: stock symbols, footprints and templates for Kictium
 KiCad's stock schematic symbols, circuit board footprints and project templates,
 made by the KiCad library team, installed for Kictium. CC-BY-SA 4.0 with an
 exception for designs made with them.
CONTROL
make_deb "$stage" kictium-libraries all
rm -rf "$stage"

stage=$work/kictium-3dmodels
install_library kicad-packages3D "$stage"
add_documents "$stage" kictium-3dmodels kicad-packages3D
normalize_modes "$stage"
write_control "$stage" kictium-3dmodels all <<CONTROL
Description: stock 3D component models for Kictium
 The 3D models of KiCad's stock footprints, made by the KiCad library team, installed
 for Kictium. CC-BY-SA 4.0 with an exception for designs made with them.
CONTROL
make_deb "$stage" kictium-3dmodels all

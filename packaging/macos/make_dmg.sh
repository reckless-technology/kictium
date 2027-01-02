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
# Makes the disk image: Kictium.app, a link to /Applications, and the source offer and notices at its root
# (docs/reckless/kictium-release.md, 9.6). The application is copied, as clones, so that the caller's stays.
#
#   packaging/macos/make_dmg.sh --app <Kictium.app> --out <image.dmg>
set -euo pipefail

app='' out=''
while [ $# -gt 0 ]; do
    case "$1" in
    --app) app=$2; shift 2 ;;
    --out) out=$2; shift 2 ;;
    *) sed -n '/^# Makes/,/caller.s stays\.$/p' "$0" >&2; exit 2 ;;
    esac
done
[ -d "$app/Contents" ] && [ -n "$out" ] || { echo "make_dmg.sh: --app and --out are needed" >&2; exit 2; }

root=$(mktemp -d "${TMPDIR:-/tmp}/kictium-image.XXXXXX")
trap 'rm -rf "$root"' EXIT
cp -cR "$app" "$root/Kictium.app"
ln -s /Applications "$root/Applications"
for file in SOURCE-OFFER.txt NOTICE LICENSE.GPLv3 LIBRARIES-NOTICE.txt; do
    cp "$app/Contents/Resources/notices/$file" "$root/$file"
done

mkdir -p "$(dirname "$out")"
# ULMO (LZMA) is the smallest format hdiutil writes; macOS 10.15 and later open it
hdiutil create -quiet -volname Kictium -srcfolder "$root" -fs HFS+ -format ULMO -ov "$out"
hdiutil verify -quiet "$out"

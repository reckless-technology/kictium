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
# Completes the installed Kictium.app with what the program's own install rules do not bring, and signs it again:
#
#   packaging/macos/finish_app.sh --app <Kictium.app> --demos <installed demos> --demos-archive <zip to write> \
#       --cache <directory> [--jobs <n>]
#
#   - KiCad's stock symbols, footprints, templates and 3D models, at the commits in ../libraries.pins, which the
#     program looks for in Contents/SharedSupport;
#   - the demonstration projects, which are not part of the application: they become an archive of their own, with
#     their licenses, as on Linux they are a package of their own;
#   - the settings of the application's fontconfig;
#   - the ad-hoc signature, over the finished bundle.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
app='' demos='' archive='' cache=''
# shellcheck disable=SC2034  # read by library-functions.sh
jobs=4
while [ $# -gt 0 ]; do
    case "$1" in
    --app) app=$2; shift 2 ;;
    --demos) demos=$2; shift 2 ;;
    --demos-archive) archive=$2; shift 2 ;;
    --cache) cache=$2; shift 2 ;;
    --jobs) jobs=$2; shift 2 ;;
    *) sed -n '/^# Completes/,/over the finished bundle\.$/p' "$0" >&2; exit 2 ;;
    esac
done
[ -d "$app/Contents" ] && [ -d "$demos" ] && [ -n "$archive" ] && [ -n "$cache" ] || {
    echo "finish_app.sh: --app, --demos, --demos-archive and --cache are needed" >&2
    exit 2
}

work=$(mktemp -d "${TMPDIR:-/tmp}/kictium-finish.XXXXXX")
trap 'rm -rf "$work"' EXIT
mkdir -p "$cache"
. "$here/../library-functions.sh"

documents=$app/Contents/Resources/notices/libraries
mkdir -p "$documents"
for name in kicad-symbols kicad-footprints kicad-templates kicad-packages3D; do
    echo "finish_app.sh: $name at $(pinned "$name")"
    # on macOS the libraries' rules install symbols/, 3dmodels/ and so on straight under the prefix
    install_library "$name" "" "$app/Contents/SharedSupport" .
    git -C "$cache/$name.git" show "$(pinned "$name"):LICENSE.md" > "$documents/LICENSE-$name.md"
done

# The demos' license list is written for the Linux package's places.
kit=$work/kictium-demos
mkdir -p "$kit"
cp -R "$demos"/. "$kit/"
cp "$root/LICENSE.CC-BY-SA-4.0" "$kit/"
sed -e 's|/usr/share/doc/kictium-demos/|kictium-demos/|g' -e 's|/usr/share/kictium/demos/|kictium-demos/|g' \
    -e 's|usr/share/kictium/demos/|kictium-demos/|g' "$root/packaging/linux/demos-copyright" > "$kit/copyright"
mkdir -p "$(dirname "$archive")"
rm -f "$archive"
(cd "$work" && zip -q -r -y "$archive" kictium-demos)
rm -rf "$demos"

mkdir -p "$app/Contents/SharedSupport/fontconfig"
cp "$root/resources/macos/fontconfig/fonts.conf" "$app/Contents/SharedSupport/fontconfig/"

codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"

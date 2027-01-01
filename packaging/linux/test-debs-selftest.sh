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
# The test of the test: a good program package passes test-debs.sh --quick, and each broken copy of it fails for the
# reason it was broken; then test-debs.sh --prove breaks the installed programs, their list and KiCad, one thing after
# another, and holds each check of the full test to fail. Run it after changing any of those scripts.
#
#   packaging/linux/test-debs-selftest.sh <kictium_...deb>
set -euo pipefail

[ $# -eq 1 ] && [ -f "$1" ] || { echo "usage: test-debs-selftest.sh <kictium deb>" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
deb=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
work=$(mktemp -d "${TMPDIR:-/tmp}/kictium-deb-selftest.XXXXXX")
trap 'rm -rf "$work"' EXIT
dpkg-deb --raw-extract "$deb" "$work/good"
status=0

# expect <name> <line the test must print> <command that breaks the unpacked copy>
expect() {
    local name=$1 wanted=$2 broken=$work/$1.deb
    cp -a "$work/good" "$work/$name"
    (cd "$work/$name" && eval "$3")
    dpkg-deb --root-owner-group -Zzstd -z1 --build "$work/$name" "$broken" > /dev/null
    rm -rf "${work:?}/$name"
    if "$here/test-debs.sh" --quick "$broken" > "$work/$name.log" 2>&1; then
        echo "NOT CAUGHT: $name"; status=1
    elif grep -qE -- "^FAIL: .*$wanted" "$work/$name.log"; then
        echo "caught: $name: $(grep -E -- "^FAIL: .*$wanted" "$work/$name.log" | head -1)"
    else
        echo "FAILED for another reason: $name"; tail -15 "$work/$name.log"; status=1
    fi
    rm -f "$broken"
}

if "$here/test-debs.sh" --quick "$deb" > "$work/good.log" 2>&1; then
    echo "passes: the package as built"
else
    echo "the package as built fails:"; grep -E '^FAIL|^test-debs' "$work/good.log"; exit 1
fi
expect linked-dependency-missing 'libcairo2\), needed by .* is not in Depends' \
    "sed -i -E 's/^(Depends:.*) libcairo2( \([^)]*\))?,/\1/' DEBIAN/control"
expect runtime-dependency-missing 'python3-venv is not in Depends' \
    "sed -i -E 's/^(Depends:.*), python3-venv/\1/' DEBIAN/control"
expect file-outside 'files outside its places.*etc/kictium-stray.conf' \
    'mkdir -p etc && echo stray > etc/kictium-stray.conf'
expect demos-in-the-program 'files outside its places.*usr/share/kictium/demos' \
    'mkdir -p usr/share/kictium/demos/x && echo stray > usr/share/kictium/demos/x/x.kicad_pro'
expect kicad-program-name 'files outside its places.*usr/bin/kicad' 'echo stray > usr/bin/kicad'
expect notice-missing 'does not carry usr/share/doc/kictium/SOURCE-OFFER.txt' \
    'rm usr/share/doc/kictium/SOURCE-OFFER.txt'
expect third-party-list-missing 'does not carry usr/share/doc/kictium/THIRD-PARTY-LICENSES.txt' \
    'rm usr/share/doc/kictium/THIRD-PARTY-LICENSES.txt'
expect library-notice-missing 'does not carry usr/share/doc/kictium/LIBRARIES-NOTICE.txt' \
    'rm usr/share/doc/kictium/LIBRARIES-NOTICE.txt'
if "$here/test-debs.sh" --prove "$deb" > "$work/prove.log" 2>&1; then
    grep -E '^(caught|passes):' "$work/prove.log"
else
    grep -E '^(caught|passes|NOT CAUGHT|FAILED)' "$work/prove.log" || true
    tail -30 "$work/prove.log"; status=1
fi
exit $status

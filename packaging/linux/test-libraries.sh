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
# The stock libraries as installed, read by the installed program. test-in-container.sh runs it as an ordinary user.
#
#   packaging/linux/test-libraries.sh [--with-3dmodels]
#
# Every library the two library tables name is there; the program reads every symbol and footprint library, so none is
# in a newer file format than it knows; and with the 3D models, a demo board's STEP export finds all of its models.
set -uo pipefail

data=/usr/share/kictium
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export HOME=$work/home
mkdir -p "$HOME"
status=0
fail() { echo "FAIL: $*"; status=1; }

# <table> <the variable its paths start with> <the directory that variable names>
check_table() {
    local table=$data/template/$1 uri missing=0 total=0
    [ -s "$table" ] || { fail "$table is not installed"; return; }
    while IFS= read -r uri; do
        uri=${uri/"\${$2}"/$data/$3}
        total=$((total + 1))
        [ -e "$uri" ] || { missing=$((missing + 1)); echo "not there: $uri"; }
    done < <(grep -o '(uri "[^"]*")' "$table" | cut -d'"' -f2)
    [ "$total" -gt 100 ] && [ "$missing" -eq 0 ] || fail "$1: $missing of its $total libraries are not there"
    echo "$1: $total libraries, all there"
}
check_table sym-lib-table KICAD10_SYMBOL_DIR symbols
check_table fp-lib-table KICAD10_FOOTPRINT_DIR footprints

count=0
for library in "$data"/symbols/*.kicad_sym; do
    kictium-cli sym upgrade --force -o "$work/out.kicad_sym" "$library" > "$work/log" 2>&1 ||
        fail "the program cannot read $library: $(tail -3 "$work/log")"
    rm -f "$work/out.kicad_sym"
    count=$((count + 1))
done
echo "read $count symbol libraries"
count=0
for library in "$data"/footprints/*.pretty; do
    kictium-cli fp upgrade --force -o "$work/out.pretty" "$library" > "$work/log" 2>&1 ||
        fail "the program cannot read $library: $(tail -3 "$work/log")"
    rm -rf "$work/out.pretty"
    count=$((count + 1))
done
echo "read $count footprint libraries"

if [ "${1:-}" = --with-3dmodels ]; then
    # How many of the models the stock footprints name are not in the stock models (reported: the libraries are
    # separate repositories and not every footprint has a model yet).
    grep -rhoE '\(model "\$\{KICAD10_3DMODEL_DIR\}/[^"]+"' "$data/footprints" | cut -d'"' -f2 | sort -u > "$work/named"
    absent=0
    while IFS= read -r model; do
        [ -e "${model/'${KICAD10_3DMODEL_DIR}'/$data/3dmodels}" ] || absent=$((absent + 1))
    done < "$work/named"
    echo "3D models named by the stock footprints: $(wc -l < "$work/named"), of which not installed: $absent"
    board=$work/pic_programmer
    cp -r /repo/demos/pic_programmer "$board"
    # The demo also names two VRML models of its own, which no STEP export can hold: the command says so and ends
    # with a status of its own, so what counts is that no stock model is reported and that the file holds the parts.
    kictium-cli pcb export step --force --subst-models -o "$work/board.step" "$board/pic_programmer.kicad_pcb" \
        > "$work/log" 2>&1 || true
    grep -E 'File not found|Could not add' "$work/log" && fail "the STEP export does not find stock models"
    [ "$(stat -c %s "$work/board.step" 2> /dev/null || echo 0)" -gt 1000000 ] || fail "the STEP file has no models in it"
    echo "STEP export of a demo board: $(du -h "$work/board.step" | cut -f1)"
fi
exit $status

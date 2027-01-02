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
# The window part of test_dmg.sh: opens a board and a schematic in the editors of the application and counts their
# windows. test_dmg.sh starts it through a LaunchAgent, in the login session, where a user starts the editors: a CI
# job's own process is in a security session of its own, which has no window server to ask.
#
#   open_editors.sh <directory>
#
# The directory, on the internal disk (a process launchd starts has no grant for a removable one), holds Kictium.app,
# the ecc83 demo, the settings, the sandbox profile and count_windows. The editors' process numbers go to pids in it and
# the exit status, last, to status.
set -euo pipefail

root=$1
program=''
finish() {
    local status=$?
    [ -n "$program" ] && kill -9 "$program" 2> /dev/null || true
    echo "$status" > "$root/status"
}
trap finish EXIT
trap 'exit 130' INT TERM

fail() { echo "open_editors.sh: $*"; exit 1; }

# The windows of $program: their sizes to $editor-windows.txt, the number of large ones in $windows
count() {
    local status
    windows=$("$root/count_windows" "$program" 2> "$root/$editor-windows.txt") || {
        status=$?
        cat "$root/$editor-windows.txt"
        fail "the windows could not be counted (status $status)"
    }
}
# whether $program has any window beside its one large one
has_more_windows() { [ "$(grep -c "^window " "$root/$editor-windows.txt")" -gt 1 ]; }
# what $program is doing, into $editor-<name>.txt, and of that the lines which show a dialog
look() { # <name>
    sample "$program" 1 -mayDie -file "$root/$editor-$1.txt" > /dev/null 2>&1 || echo "sample failed"
    grep -E "ShowModal|ShowQuasiModal|runModal|Dialog|DIALOG|PROGRESS|Progress" "$root/$editor-$1.txt" |
        head -40 || true
}

cd "$root"
echo "session: $(launchctl managername)"

opens() { # <editor> <file of the ecc83 demo>
    local editor=$1 file=$root/ecc83/$2 lock windows=0 second
    lock=$root/ecc83/~$2.lck
    rm -f "$root"/ecc83/~*
    sandbox-exec -f "$root/profile.sb" env -i HOME="$root/home" CFFIXED_USER_HOME="$root/home" TMPDIR="$root/tmp" \
        PATH=/usr/bin:/bin:/usr/sbin:/sbin KICTIUM_CONFIG_HOME="$root/config" KICTIUM_CACHE_HOME="$root/cache" \
        KICTIUM_DOCUMENTS_HOME="$root/documents" \
        "$root/Kictium.app/Contents/Applications/kictium-$editor.app/Contents/MacOS/kictium-$editor" "$file" \
        > "$root/$editor.log" 2>&1 &
    program=$!
    echo "$program" >> "$root/pids"
    for second in $(seq 120); do
        kill -0 "$program" 2> /dev/null || { tail -20 "$root/$editor.log"; fail "$editor ended by itself"; }
        count
        [ -e "$lock" ] && [ "$windows" -gt 0 ] && break
        sleep 1
    done
    # A second window of 546 x 176 while the file loads is the progress dialog ("Load PCB", "Load Schematic"), which
    # runs modal and is gone when the load is done.  Any window still beside the main one 10 s later fails the test.
    echo "$editor, as soon as it had its window:"
    cat "$root/$editor-windows.txt"
    if has_more_windows; then look first-sample; fi
    sleep 10
    kill -0 "$program" 2> /dev/null || { tail -20 "$root/$editor.log"; fail "$editor ended after opening $2"; }
    count
    echo "$editor, 10 s later:"
    cat "$root/$editor-windows.txt"
    [ -e "$lock" ] || { tail -20 "$root/$editor.log"; fail "$editor did not open $2 within $second s"; }
    [ "$windows" -gt 0 ] || fail "$editor has no window"
    # a second window by now is a question or a message in front of the user: none is expected
    if has_more_windows; then
        look sample
        fail "$editor has more than its one window: see $editor-sample.txt"
    fi
    # each editor is a bundle of its own inside the application, and has to find the same fontconfig settings
    if grep "Fontconfig error" "$root/$editor.log"; then fail "$editor's fontconfig has no settings"; fi
    echo "$editor opened $2 in a window"
    kill -9 "$program"
    wait "$program" 2> /dev/null || true
    program=''
}
opens pcb ecc83-pp.kicad_pcb
opens sch ecc83-pp.kicad_sch

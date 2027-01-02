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
# Tests the disk image as a Mac without anything of the build would meet it: the application is copied out of the
# image, and everything runs under sandbox-exec, which refuses the build's folders, Homebrew and the KiCad settings of
# the user. For a CI machine only, never a desktop somebody uses: windows are opened only on a Mac without a battery.
#
#   packaging/macos/test_dmg.sh --image <dmg> --demos <zip> --work <new directory> [--deny <directory>]...
#
#   - the sandbox does refuse (a file of Homebrew's and one of the build's are read outside it and not inside);
#   - the command line program runs; the simulator loads its code models and simulates;
#   - the stock symbol and footprint libraries are found (ERC and DRC, and the same with empty tables to show that the
#     check sees their absence);
#   - the 3D engine renders a board with the stock models, and differently without them;
#   - its translations are all there, and a run with German chosen prints German;
#   - on a Mac without a battery, the board and schematic editors open a file in their windows, started in the login
#     session by a temporary LaunchAgent (open_editors.sh). The 3D viewer's window is not tested: nothing but a click
#     opens it.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
image='' demos='' work=''
deny=()
while [ $# -gt 0 ]; do
    case "$1" in
    --image) image=$2; shift 2 ;;
    --demos) demos=$2; shift 2 ;;
    --work) work=$2; shift 2 ;;
    --deny) deny+=( "$2" ); shift 2 ;;
    *) sed -n '/^# Tests/,/nothing but a click opens it\.$/p' "$0" >&2; exit 2 ;;
    esac
done
[ -f "$image" ] && [ -f "$demos" ] && [ -n "$work" ] || { echo "test_dmg.sh: --image, --demos and --work" >&2; exit 2; }

fail() { echo "test_dmg.sh: $*" >&2; exit 1; }

mkdir -p "$work"/{volume,Applications,home,tmp,config,cache,documents}
work=$(cd "$work" && pwd -P)
image=$(cd "$(dirname "$image")" && pwd -P)/$(basename "$image")
demos=$(cd "$(dirname "$demos")" && pwd -P)/$(basename "$demos")
internal='' agent=''
saved="$HOME/Library/Saved Application State"
existing=$(ls "$saved" 2> /dev/null || true)
# the editors' preferences, which macOS keeps in the user's own Library whatever CFFIXED_USER_HOME says
own=''
for domain in com.recklesstechnology.kictium.pcbnew com.recklesstechnology.kictium.eeschema; do
    [ -e "$HOME/Library/Preferences/$domain.plist" ] || own+=" $domain"
done

finish() {
    [ -n "$agent" ] && launchctl bootout "$agent" 2> /dev/null || true
    if [ -n "$internal" ]; then
        # the editors the agent started, if they outlived it: only a process which is still a program of the copy
        while read -r editor; do
            if [[ "$(ps -o command= -p "$editor" 2> /dev/null)" == *"$internal"* ]]; then kill -9 "$editor" || true; fi
        done < <(cat "$internal/pids" 2> /dev/null)
        rm -rf "$internal"
    fi
    if [ -n "$agent" ]; then
        for domain in $own; do
            defaults delete "$domain" > /dev/null 2>&1 || true
            rm -f "$HOME/Library/Preferences/$domain.plist"
        done
    fi
    hdiutil detach "$work/volume" -quiet -force 2> /dev/null || true
    # what the window system keeps of the editors opened here, and only what was not there before
    for state in "$saved"/*kictium*; do
        [ -e "$state" ] && ! grep -qxF "$(basename "$state")" <<< "$existing" && rm -rf "$state"
    done
    return 0
}
trap finish EXIT
trap 'exit 130' INT TERM

hdiutil attach "$image" -readonly -nobrowse -noautoopen -quiet -mountpoint "$work/volume"
for entry in Kictium.app Applications SOURCE-OFFER.txt NOTICE LICENSE.GPLv3 LIBRARIES-NOTICE.txt; do
    [ -e "$work/volume/$entry" ] || fail "the image has no $entry"
done
cp -R "$work/volume/Kictium.app" "$work/Applications/"
hdiutil detach "$work/volume" -quiet
app=$work/Applications/Kictium.app
codesign --verify --deep --strict "$app"
unzip -q "$demos" -d "$work"
cp "$here/ngspice_check.py" "$work/"

# what is refused includes the folder this may have been started in, which every shell and program then complains of
cd "$work"

# -- the sandbox ------------------------------------------------------------------------------------------------------

refused=( /opt/homebrew /usr/local /Applications/KiCad "/Library/Application Support/kicad"
    "/Library/Application Support/kictium" "$HOME/Library/Preferences/kicad" "$HOME/Library/Application Support/kicad"
    "$HOME/Documents/KiCad" "$HOME/Library/Preferences/kictium" "$HOME/Library/Application Support/kictium" )
for directory in "${deny[@]}"; do refused+=( "$(cd "$directory" && pwd -P)" ); done
{
    echo '(version 1)'
    echo '(allow default)'
    for directory in "${refused[@]}"; do
        echo "(deny file-read* file-write* (subpath \"$directory\"))"
    done
} > "$work/profile.sb"

sandboxed() {
    sandbox-exec -f "$work/profile.sb" env -i HOME="$work/home" CFFIXED_USER_HOME="$work/home" TMPDIR="$work/tmp" \
        PATH=/usr/bin:/bin:/usr/sbin:/sbin KICTIUM_CONFIG_HOME="$work/config" KICTIUM_CACHE_HOME="$work/cache" \
        KICTIUM_DOCUMENTS_HOME="$work/documents" "$@"
}

for file in "$(find /opt/homebrew/Cellar -type f -name '*.dylib' 2> /dev/null | head -1)" "$here/test_dmg.sh"; do
    [ -f "$file" ] || fail "no file to show the sandbox with"
    head -c 1 "$file" > /dev/null || fail "$file cannot be read even outside the sandbox"
    if sandboxed head -c 1 "$file" > /dev/null 2> "$work/refusal.txt"; then fail "the sandbox let $file be read"; fi
    grep -q "Operation not permitted" "$work/refusal.txt" || fail "$file: $(cat "$work/refusal.txt")"
    echo "the sandbox refuses $file"
done

# -- without windows ---------------------------------------------------------------------------------------------------

cli=$app/Contents/MacOS/kictium-cli
sandboxed "$cli" version --format about 2>&1 | tee "$work/version.log"
echo "--- simulator"
sandboxed /usr/bin/python3 "$work/ngspice_check.py" "$app/Contents/Frameworks/libngspice.0.dylib" \
    "$app/Contents/PlugIns/sim/ngspice"

echo "--- stock libraries"
settings=$work/config/10.99
rm -rf "$settings"
mkdir -p "$settings"
cat > "$settings/kicad_common.json" << 'SETTINGS'
{ "do_not_show_again": { "update_check_prompt": true, "data_collection_prompt": true } }
SETTINGS
empty_tables() {
    for kind in sym fp design_block; do
        printf '(%s_lib_table\n  (version 7)\n)\n' "$kind" > "$settings/${kind//_/-}-lib-table"
    done
}
reports() { # <name>
    sandboxed "$cli" sch erc -o "$work/$1-erc.txt" "$work/kictium-demos/video/video.kicad_sch" 2>&1 |
        tee "$work/$1.log"
    sandboxed "$cli" pcb drc -o "$work/$1-drc.txt" "$work/kictium-demos/pic_programmer/pic_programmer.kicad_pcb" 2>&1 |
        tee -a "$work/$1.log"
}
missing() { grep -cE "does not include the $2 library" "$work/$1.txt" || true; }

empty_tables
reports without
# the tables the first-run wizard would make
for kind in sym fp; do cp "$app/Contents/SharedSupport/template/$kind-lib-table" "$settings/"; done
reports with
for check in "erc symbol" "drc footprint"; do
    read -r report kind <<< "$check"
    absent=$(missing "without-$report" "$kind") present=$(missing "with-$report" "$kind")
    echo "$kind libraries not found: $present with the stock tables, $absent with empty ones"
    [ "$absent" -gt 0 ] || fail "the $report report does not show a missing $kind library"
    [ "$present" -eq 0 ] || fail "stock $kind libraries are not found: see with-$report.txt"
done

# the application's fontconfig finds its settings: without them it has no font of the system's at all
if grep -h "Fontconfig error" "$work"/version.log "$work"/with*.log; then fail "fontconfig has no settings"; fi

echo "--- languages"
# The same DRC with German chosen in the settings, as a user's Preferences write it: the program has to find the catalog
# inside the application (#1188 was that fault on Windows).  The settings are English again afterwards.
cp "$settings/kicad_common.json" "$work/kicad_common.english.json"
cat > "$settings/kicad_common.json" << 'SETTINGS'
{ "do_not_show_again": { "update_check_prompt": true, "data_collection_prompt": true },
  "system": { "language": "Deutsch" } }
SETTINGS
sandboxed "$cli" pcb drc -o "$work/german-drc.txt" \
    "$work/kictium-demos/pic_programmer/pic_programmer.kicad_pcb" 2>&1 | tee "$work/german.log"
# a report cannot go into a file as if it were a folder: wxWidgets says so, in its own words
: > "$work/not-a-folder"
sandboxed "$cli" pcb drc -o "$work/not-a-folder/drc.txt" \
    "$work/kictium-demos/pic_programmer/pic_programmer.kicad_pcb" > "$work/german-wx.log" 2>&1 || true
cat "$work/german-wx.log"
cp "$work/kicad_common.english.json" "$settings/kicad_common.json"
/usr/bin/python3 "$here/check_languages.py" --linguas "$here/../../translation/pofiles/LINGUAS" \
    --catalogs "$app/Contents/SharedSupport/internat" --language de --output "$work/german.log" \
    --wx-output "$work/german-wx.log" ||
    fail "the application's translations are not all there, or not used"

echo "--- 3D"
board=$work/kictium-demos/pic_programmer/pic_programmer.kicad_pcb
sandboxed "$cli" pcb render -o "$work/with-models.png" "$board"
sandboxed env KICAD8_3DMODEL_DIR="$work/none" KICAD9_3DMODEL_DIR="$work/none" KICAD10_3DMODEL_DIR="$work/none" \
    "$cli" pcb render -o "$work/without-models.png" "$board"
[ -s "$work/with-models.png" ] || fail "no picture was rendered"
if cmp -s "$work/with-models.png" "$work/without-models.png"; then
    fail "the board looks the same without the stock 3D models: they were not loaded"
fi
echo "rendered with and without the stock models: the pictures differ"

# -- windows -----------------------------------------------------------------------------------------------------------

summary() { echo "$*"; [ -z "${GITHUB_STEP_SUMMARY:-}" ] || echo "$*" >> "$GITHUB_STEP_SUMMARY"; }

# anything but the plain answer of a Mac on mains alone counts as a battery
if [ "$(pmset -g batt)" != "Now drawing from 'AC Power'" ]; then
    echo "::warning::windows NOT tested: this Mac has a battery"
    summary "windows NOT tested: this Mac has a battery"
    exit 0
fi

echo "--- windows"
# The editors are started as a user starts them, in the login session, by a LaunchAgent of this run's own: the job's
# process is in a security session which has no window server.  A process launchd starts has no grant for a removable
# disk, so all it reads is copied to the internal one.
internal=$(mktemp -d /private/tmp/kictium-windows.XXXXXX)
needed=$(($(du -sk "$app" | cut -f1) + 5000000))
free=$(df -k "$internal" | awk 'NR == 2 { print $4 }')
[ "$free" -gt "$needed" ] || fail "the internal disk has $free KiB free, and $needed are needed"
mkdir -p "$internal"/{home,tmp,cache,documents}
cp -R "$app" "$internal/"
cp -R "$work/kictium-demos/ecc83" "$work/config" "$work/profile.sb" "$internal/"
cp "$here/open_editors.sh" "$internal/"
swiftc -o "$internal/count_windows" "$here/count_windows.swift" || fail "count_windows.swift does not compile"

label=com.recklesstechnology.kictium-windows.${GITHUB_RUN_ID:-0}.${GITHUB_RUN_ATTEMPT:-0}.$$
cat > "$internal/agent.plist" << PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key><string>$label</string>
    <key>ProgramArguments</key>
    <array><string>/bin/bash</string><string>$internal/open_editors.sh</string><string>$internal</string></array>
    <key>RunAtLoad</key><true/>
    <key>WorkingDirectory</key><string>$internal</string>
    <key>StandardOutPath</key><string>$internal/agent.log</string>
    <key>StandardErrorPath</key><string>$internal/agent.log</string>
</dict>
</plist>
PLIST
agent=gui/$(id -u)/$label
launchctl bootstrap "gui/$(id -u)" "$internal/agent.plist" || fail "the LaunchAgent did not start"
for second in $(seq 600); do
    [ -s "$internal/status" ] && break
    sleep 1
done
cp "$internal"/*.log "$internal"/*.txt "$work/" 2> /dev/null || true
[ -s "$internal/agent.log" ] || fail "the editors' test left no log within $second s: it did not run"
cat "$internal/agent.log"
[ -s "$internal/status" ] || fail "the editors' test did not end within $second s"
status=$(cat "$internal/status")
[ "$status" = 0 ] || fail "the editors' test failed with status $status"
[ "$(grep -c "^pcb opened \|^sch opened " "$internal/agent.log")" = 2 ] || fail "not both editors were seen to open"
summary "windows tested"

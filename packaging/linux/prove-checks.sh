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
# Sourced by test-in-container.sh in mode "prove" (test-debs-selftest.sh), with the package and the test tools
# installed: the checks of the full test, each held to fail when what it looks for is broken. Nothing here is a verdict
# on the package; the container is thrown away.

proof_failures=0

# caught <name> <log> <line the check must print>...
caught() {
    local name=$1 log=$2 wanted
    shift 2
    for wanted in "$@"; do
        if grep -qE -- "^FAIL: .*$wanted" "$log"; then
            echo "caught: $name: $(grep -E -- "^FAIL: .*$wanted" "$log" | head -1 | cut -c1-220)"
        else
            echo "NOT CAUGHT: $name: no line matching '$wanted'"
            tail -25 "$log"
            proof_failures=$((proof_failures + 1))
        fi
    done
}

# must_pass <name> <command>...
must_pass() {
    local name=$1
    shift
    if "$@" > /tmp/proof.log 2>&1; then
        echo "passes: $name"
    else
        echo "FAILED, though nothing was broken: $name"
        tail -25 /tmp/proof.log
        proof_failures=$((proof_failures + 1))
    fi
}

# put a script in a program's place, which gets the real one as $real; restore <program> puts it back
stand_in() { # <program> <script>
    mv "/usr/bin/$1" "/usr/bin/$1.real"
    printf '#!/bin/bash\nreal=/usr/bin/%s.real\n%s\n' "$1" "$2" > "/usr/bin/$1"
    chmod 0755 "/usr/bin/$1"
}
restore() { mv "/usr/bin/$1.real" "/usr/bin/$1"; }

list=$extracted/usr/share/doc/kictium/THIRD-PARTY-LICENSES.txt
libraries_check() { python3 $checks libraries "${1:-/tmp/files-kictium}" "${2:-$list}"; }

must_pass "the programs, the About box and what they write" run_installed
must_pass "the third-party list" libraries_check

# The recommended packages and the bill of materials
must_pass "a bill of materials through xsltproc" bill_of_materials
check_recommended no-such-package-for-kictium > /tmp/proof.log 2>&1
caught "a recommended package that does not exist" /tmp/proof.log \
    'recommended package no-such-package-for-kictium cannot be installed'
stand_in xsltproc 'exit 1'
bill_of_materials > /tmp/proof.log 2>&1 && echo "NOT CAUGHT: a broken xsltproc passed" &&
    proof_failures=$((proof_failures + 1))
restore xsltproc
caught "a bill of materials not made" /tmp/proof.log 'xsltproc cannot make a bill of materials'

# wxWidgets' translations come from a package of their own
must_pass "the translations" translations
apt-get remove -y -qq wx3.2-i18n > /tmp/apt-wx.log 2>&1 || fail "apt cannot remove wx3.2-i18n"
translations > /tmp/proof.log 2>&1
caught "no wxWidgets translations" /tmp/proof.log "wxWidgets' messages are not translated"
apt-get install -y -qq wx3.2-i18n > /tmp/apt-wx.log 2>&1 || fail "apt cannot install wx3.2-i18n again"

# The programs: one shows a window without its file, the About box lacks the thanks and the license's version and is
# expected to give other versions, and a program writes in KiCad's settings.
cp /usr/bin/kictium /tmp/kictium.real
python3 - <<'PYTHON'
path = '/usr/bin/kictium'
data = open( path, 'rb' ).read()
for old in ( b'Many thanks to the KiCad developers', b'version 3 only' ):
    assert old in data, old
    data = data.replace( old, b'-' * len( old ) )
open( path, 'wb' ).write( data )
PYTHON
stand_in kictium-sch 'exec "$real"'
stand_in kictium-cli 'mkdir -p "$HOME/.config/kicad" && echo stray > "$HOME/.config/kicad/stray"; exec "$real" "$@"'
saved_versions=$about_versions
about_versions='--version 9.9.9 --base-version 1.0'
run_installed > /tmp/proof.log 2>&1 && echo "NOT CAUGHT: a broken install passed" &&
    proof_failures=$((proof_failures + 1))
about_versions=$saved_versions
cp /tmp/kictium.real /usr/bin/kictium
restore kictium-sch
restore kictium-cli
caught "a program without its file" /tmp/proof.log 'kictium-sch did not come up with its own window'
caught "the About box" /tmp/proof.log 'does not say the Kictium version' 'does not say the KiCad version' \
    'does not say the thanks to KiCad' 'does not name that it is version 3 only'
caught "a write outside Kictium's folders" /tmp/proof.log 'made .config/kicad/stray, outside'

# The third-party list, against what the programs need and what was built in
{ grep -v -e '^    libz\.so' -e 'third-party/clipper2/' "$list"; } > /tmp/short-list.txt
{ cat /tmp/files-kictium; echo usr/share/kictium/fonts/new/New.ttf; } > /tmp/more-files
libraries_check /tmp/more-files /tmp/short-list.txt > /tmp/proof.log 2>&1 &&
    echo "NOT CAUGHT: a short list passed" && proof_failures=$((proof_failures + 1))
caught "the third-party list" /tmp/proof.log 'needs libz\.so\.1' 'thirdparty/clipper2 is built in' \
    'fonts in usr/share/kictium/fonts/new'

# What installing changes: a package whose script writes a file of no package
dpkg-deb --raw-extract "${deb_of[kictium]}" /tmp/scripted
printf '#!/bin/sh\necho stray > /etc/kictium-stray.conf\n' > /tmp/scripted/DEBIAN/postinst
chmod 0755 /tmp/scripted/DEBIAN/postinst
dpkg-deb --root-owner-group -Zzstd -z1 --build /tmp/scripted /tmp/scripted.deb > /dev/null
apt-get remove -y -qq kictium > /tmp/apt-again.log 2>&1
python3 $checks snapshot /tmp/before.json
apt-get install -y -qq --no-install-recommends /tmp/scripted.deb >> /tmp/apt-again.log 2>&1
python3 $checks snapshot /tmp/after.json
python3 $checks changed /tmp/before.json /tmp/after.json /tmp/files-kictium > /tmp/proof.log 2>&1 &&
    echo "NOT CAUGHT: an install that writes elsewhere passed" && proof_failures=$((proof_failures + 1))
caught "an install that writes elsewhere" /tmp/proof.log 'made /etc/kictium-stray\.conf'
rm -rf /tmp/scripted /tmp/scripted.deb /etc/kictium-stray.conf

# KiCad: its opening of files, and of what Kictium saved
install_kicad
install -d -o tester /tmp/kicad
cp -r /usr/share/kicad/demos/pic_programmer /tmp/kicad/demo
chown -R tester /tmp/kicad
starts_kicad() { su tester -c "python3 $checks kicad-starts /tmp/kicad/demo /tmp/kicad"; }
round_trips() {
    rm -rf /tmp/kicad/round-trip /tmp/kicad/before /tmp/kicad/after
    su tester -c "python3 $checks round-trip /usr/share/kicad/demos/pic_programmer /tmp/kicad"
}
must_pass "KiCad opens its files" starts_kicad
must_pass "KiCad reads what Kictium saved" round_trips

mv /usr/bin/_eeschema.kiface /tmp/eeschema.kiface
starts_kicad > /tmp/proof.log 2>&1 && echo "NOT CAUGHT: a broken KiCad passed" &&
    proof_failures=$((proof_failures + 1))
mv /tmp/eeschema.kiface /usr/bin/_eeschema.kiface
caught "KiCad that cannot open a file" /tmp/proof.log "KiCad's eeschema did not come up"

# Kictium saves the board not at all, and the schematic in a format of its own
stand_in kictium-cli '[ "$1 $2" = "pcb upgrade" ] && exit 0
"$real" "$@" || exit
[ "$1 $2" = "sch upgrade" ] && sed -i "s/(version [0-9]*)/(version 29999999)/" "${@: -1}"'
round_trips > /tmp/proof.log 2>&1 && echo "NOT CAUGHT: a broken save passed" &&
    proof_failures=$((proof_failures + 1))
restore kictium-cli
caught "a file not saved" /tmp/proof.log 'kicad_pcb was not saved by Kictium'
caught "a file KiCad cannot read" /tmp/proof.log 'cannot sch export netlist'

[ "$proof_failures" -eq 0 ] || { echo "test-debs: $proof_failures checks did not fail as they must"; exit 1; }
echo "test-debs: every check failed when what it looks for was broken"

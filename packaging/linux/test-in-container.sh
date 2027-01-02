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
# Run by test-debs.sh inside a throwaway container, as root. In this order, so that nothing installed for the test can
# stand in for a dependency a package does not declare:
#
#   1. each package's control fields, its files (only in its own places) and its notices, before anything is installed;
#   2. apt-get install --no-install-recommends of the packages alone, then every library every program needs found, and
#      owned by a package that Depends names, and everything loaded at run time present and working;
#   3. (full mode) every recommended package, by name, and the test tools; tools/reckless/check_kictium_install.py
#      --run on the installed programs (each shows its own window with its file, the About box says what it must,
#      nothing is written outside Kictium's folders), a bill of materials through xsltproc, the third-party list against
#      what the programs need, an install that changes nothing but its own files, the menu entries; then KiCad's own
#      packages beside it: KiCad opens its files, reads what Kictium saved of a project it wrote, and keeps its
#      settings; which program a desktop opens each file type with (alone, and beside KiCad in either install order,
#      with gerbv, and after a choice of the user's); then removal, which must leave nothing of Kictium behind and KiCad
#      still working.
#
# Mode "prove" (test-debs-selftest.sh) breaks each thing those checks look for and holds them to fail.
#
# Every failure of a stage is printed before the stage ends the run.
set -euo pipefail

mode=${1:-full}
export DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8
failures=0
fail() { echo "FAIL: $*"; failures=$((failures + 1)); }
stage_end() {
    if [ "$failures" -ne 0 ]; then echo "test-debs: FAILED ($failures) in stage: $1"; exit 1; fi
    echo "test-debs: passed stage: $1"
}
# The unmodified KiCad the packages are held beside, from KiCad's own archive: the one place its version is named. It
# has to read the file formats Kictium writes, which no KiCad before 11 does.
kicad_version=11.0
kicad_ppa=ppa:kicad/kicad-$kicad_version-releases
multiarch=x86_64-linux-gnu
private_libraries=/usr/lib/$multiarch/kictium

# The Docker image drops documentation and translations on install; a user's system does not.
rm -f /etc/dpkg/dpkg.cfg.d/excludes

debs=(/debs/*.deb)
extracted=/tmp/x
mkdir -p "$extracted"

# ---- 1. the packages themselves -------------------------------------------------------------------------------------

# The places each package may put a file, as extended regular expressions on the path without its leading slash.
allowed_files() {
    case "$1" in
    kictium)
        echo '^usr/bin/(kictium(-[a-z]+)?|_kictium-[a-z]+\.kiface)$'
        echo "^usr/lib/$multiarch/kictium/"
        echo '^usr/share/kictium/(fonts|internat|plugins|resources|schemas|template|libwmf)/'
        echo '^usr/share/kictium/(LIBRARIES-NOTICE\.txt|LICENSE\.CC-BY-SA-4\.0)$'
        echo '^usr/share/doc/kictium/'
        echo '^usr/share/applications/com\.recklesstechnology\.kictium[a-z.]*\.desktop$'
        echo '^usr/share/icons/hicolor/[0-9a-z]+/(apps|mimetypes)/[^/]*kictium[^/]*\.(png|svg)$'
        echo '^usr/share/mime/packages/[^/]*kictium[^/]*\.xml$'
        echo '^usr/share/metainfo/com\.recklesstechnology\.kictium[a-z.]*\.metainfo\.xml$'
        echo '^usr/share/bash-completion/completions/kictium-cli$'
        echo '^usr/share/zsh/site-functions/_kictium-cli$'
        ;;
    kictium-demos)
        echo '^usr/share/kictium/demos/'
        echo '^usr/share/doc/kictium-demos/'
        ;;
    kictium-libraries)
        echo '^usr/share/kictium/(symbols|footprints|template)/'
        echo '^usr/share/doc/kictium-libraries/'
        ;;
    kictium-3dmodels)
        echo '^usr/share/kictium/3dmodels/'
        echo '^usr/share/doc/kictium-3dmodels/'
        ;;
    esac
}

# The files each package must carry: without them it may not be given to anyone (GPL, CC-BY-SA) or does not work.
required_files() {
    case "$1" in
    kictium)
        printf '%s\n' usr/share/doc/kictium/{copyright,SOURCE-OFFER.txt,THIRD-PARTY-LICENSES.txt,LIBRARIES-NOTICE.txt} \
            usr/share/doc/kictium/{NOTICE,LICENSE.GPLv3,LICENSE.CC-BY-SA-4.0} usr/share/kictium/LIBRARIES-NOTICE.txt \
            usr/share/kictium/internat/de/kicad.mo \
            usr/share/doc/kictium/third-party/house-fonts/{OFL-MonaspaceXenon.txt,OFL-NotoSerif.txt} \
            usr/share/doc/kictium/third-party/libwmf/fonts/{LICENSE,LICENSE-Carlito.txt,LICENSE-SourceSans.txt} \
            usr/share/doc/kictium/third-party/libwmf/fonts/LICENSE-KiCadOrCADElephant.txt
        ;;
    kictium-demos)
        printf '%s\n' usr/share/doc/kictium-demos/{copyright,LICENSE.CC-BY-SA-4.0}
        ;;
    kictium-libraries | kictium-3dmodels)
        printf '%s\n' "usr/share/doc/$1/copyright" "usr/share/doc/$1/LIBRARIES-NOTICE.txt" \
            "usr/share/doc/$1/LICENSE.CC-BY-SA-4.0"
        ;;
    esac
}

declare -A deb_of
for deb in "${debs[@]}"; do
    package=$(dpkg-deb -f "$deb" Package)
    deb_of[$package]=$deb
    echo "== $package $(dpkg-deb -f "$deb" Version): $(du -h "$deb" | cut -f1) compressed," \
        "$(dpkg-deb -f "$deb" Installed-Size) KiB installed"
    case "$package" in
    kictium) architecture=amd64 ;;
    kictium-demos | kictium-libraries | kictium-3dmodels) architecture=all ;;
    *) fail "unknown package $package"; continue ;;
    esac
    [ "$(dpkg-deb -f "$deb" Architecture)" = "$architecture" ] || fail "$package is not Architecture: $architecture"
    for field in Maintainer Description Version; do
        [ -n "$(dpkg-deb -f "$deb" $field)" ] || fail "$package has no $field"
    done
    control=/tmp/control-$package
    dpkg-deb -e "$deb" "$control"
    for script in preinst postinst prerm postrm; do
        [ ! -e "$control/$script" ] || fail "$package has a maintainer script, $script"
    done
    listing=/tmp/files-$package
    dpkg-deb --fsys-tarfile "$deb" | tar -t | sed -e 's,^\./,,' | grep -v -e '/$' -e '^$' > "$listing" || true
    [ -s "$listing" ] || fail "$package holds no file"
    outside=$(grep -E -v -f <(allowed_files "$package") "$listing" || true)
    [ -z "$outside" ] || fail "$package has $(echo "$outside" | wc -l) files outside its places, the first:" \
        $(echo "$outside" | head -5)
    while IFS= read -r required; do
        grep -qxF "$required" "$listing" || fail "$package does not carry $required"
    done < <(required_files "$package")
    dpkg-deb -x "$deb" "$extracted"
done
[ -n "${deb_of[kictium]:-}" ] || [ "${#deb_of[@]}" -gt 0 ] || fail "no package"
# Every demo is under a license of its own, and its package names each one.
if [ -n "${deb_of[kictium-demos]:-}" ]; then
    notice=$extracted/usr/share/doc/kictium-demos/copyright
    for demo in "$extracted"/usr/share/kictium/demos/*/; do
        demo=$(basename "$demo")
        grep -qF "usr/share/kictium/demos/${demo// /?}/*" "$notice" ||
            fail "the demos' copyright file does not name the license of $demo"
    done
fi
shared=$(cat /tmp/files-* | sort | uniq -d)
[ -z "$shared" ] || fail "two packages hold the same file: $(echo "$shared" | head -5)"
stage_end "package contents"

# ---- 2. the dependencies --------------------------------------------------------------------------------------------

apt-get update -qq
apt-get install -y -qq --no-install-recommends "${debs[@]}" > /tmp/apt-install.log 2>&1 ||
    { tail -30 /tmp/apt-install.log; fail "apt cannot install the packages"; }
stage_end "apt install"

if [ -n "${deb_of[kictium]:-}" ]; then
    deb=${deb_of[kictium]}
    names() { dpkg-deb -f "$deb" "$1" | tr ',|' '\n\n' | sed -e 's/(.*//' -e 's/[[:space:]]//g' -e '/^$/d'; }
    depends=$(names Depends)
    recommends=$(names Recommends)
    echo "Depends: $(dpkg-deb -f "$deb" Depends)"
    echo "Recommends: $(dpkg-deb -f "$deb" Recommends)"

    elves=()
    while IFS= read -r file; do
        [ -f "/$file" ] && [ "$(head -c 4 "/$file" | od -An -c | tr -d ' ')" = '177ELF' ] && elves+=("/$file")
    done < /tmp/files-kictium
    echo "${#elves[@]} programs, kiface modules and libraries"
    [ "${#elves[@]}" -ge 10 ] || fail "only ${#elves[@]} binaries in the program package"

    for elf in "${elves[@]}"; do
        missing=$(ldd "$elf" 2> /dev/null | grep 'not found' || true)
        [ -z "$missing" ] || fail "$elf: $(echo $missing)"
    done
    stage_end "every library found"

    # binutils comes after the check above, so that nothing of it can stand in for a missing library.
    apt-get install -y -qq --no-install-recommends binutils > /tmp/apt-binutils.log 2>&1
    # The names a program may depend on a library by, other than its owner's: what the library's own package says in
    # its shlibs and symbols files (libjpeg.so.8 is in libjpeg-turbo8 and is depended on as libjpeg8).
    names_for_library() { # <package> <soname>
        local base=${2%%.so*} major=${2##*.so.}
        cat /var/lib/dpkg/info/"$1".shlibs /var/lib/dpkg/info/"$1":*.shlibs 2> /dev/null |
            awk -v base="$base" -v major="$major" '$1 == base && $2 == major {print $3}' || true
        cat /var/lib/dpkg/info/"$1".symbols /var/lib/dpkg/info/"$1":*.symbols 2> /dev/null |
            awk -v soname="$2" '$1 == soname {print $2}' || true
    }
    declare -A owner_of
    for elf in "${elves[@]}"; do
        resolved=$(ldd "$elf")
        for soname in $(objdump -p "$elf" | awk '/NEEDED/ {print $2}'); do
            path=$(echo "$resolved" | awk -v name="$soname" '$1 == name && $2 == "=>" {print $3; exit}')
            [ -n "$path" ] || continue
            case "$path" in "$private_libraries"/*) continue ;; /usr/bin/*) continue ;; esac
            if [ -z "${owner_of[$soname]:-}" ]; then
                real=$(readlink -f "$path")
                owner=
                for candidate in "$real" "${real#/usr}" "$path" "${path#/usr}"; do
                    owner=$(dpkg -S "$candidate" 2> /dev/null | head -1 | cut -d: -f1) || true
                    [ -z "$owner" ] || break
                done
                owner_of[$soname]=${owner:-nobody}
                accepted=$(printf '%s\n' "${owner:-nobody}"; names_for_library "${owner:-nobody}" "$soname")
                grep -qxF -f <(echo "$accepted") <<< "$depends" ||
                    fail "$soname (of ${owner:-no package}), needed by ${elf##*/}, is not in Depends"
            fi
        done
    done

    # What is loaded at run time and so not linked: ldd knows nothing of it. package:field
    for entry in libngspice0:Depends ngspice:Depends python3:Depends python3-venv:Depends librsvg2-common:Depends \
        xsltproc:Recommends xdg-utils:Recommends; do
        package=${entry%:*}
        list=$depends
        [ "${entry#*:}" = Depends ] || list=$(printf '%s\n%s' "$depends" "$recommends")
        grep -qxF -- "$package" <<< "$list" || fail "$package is not in ${entry#*:}"
    done
    python3 -c 'import ctypes; ctypes.CDLL("libngspice.so.0")' || fail "libngspice.so.0 does not load"
    [ -f "/usr/lib/$multiarch/ngspice/analog.cm" ] || fail "ngspice's code models are not installed"
    python3 -m venv --system-site-packages /tmp/venv && /tmp/venv/bin/python3 -m pip --version > /dev/null ||
        fail "python3 cannot make a virtual environment with pip, which plug-ins need"
    compgen -G "/usr/lib/$multiarch/gdk-pixbuf-2.0/*/loaders/*svg*" > /dev/null || fail "no SVG image loader"
    stage_end "dependencies"
fi

if [ "$mode" = quick ]; then
    echo "test-debs: passed (quick: no program was started, nothing removed)"
    exit 0
fi

# ---- 3. the programs, and removal -----------------------------------------------------------------------------------

# apt does not go back for the Recommends of a package installed without them, so each is installed by its name. The
# fork's own data packages come from no archive: one that was not given is not checked, and said to be.
check_recommended() { # <name>...
    local package
    for package in "$@"; do
        case "$package" in
        kictium-demos | kictium-libraries | kictium-3dmodels)
            [ -n "${deb_of[$package]:-}" ] || { echo "recommended $package: not given to this test"; continue; } ;;
        esac
        apt-get install -y -qq "$package" > /tmp/apt-recommended.log 2>&1 ||
            {
                tail -15 /tmp/apt-recommended.log
                fail "the recommended package $package cannot be installed"
                continue
            }
        [ "$(dpkg-query -W -f '${db:Status-Status}' "$package" 2> /dev/null)" = installed ] ||
            fail "the recommended package $package is not installed"
    done
}
# shellcheck disable=SC2086 # one name a word
check_recommended ${recommends:-}
apt-get install -y -qq xvfb xdotool desktop-file-utils appstream imagemagick tesseract-ocr locales > /tmp/apt-tools.log 2>&1 ||
    { tail -30 /tmp/apt-tools.log; fail "apt cannot install the test tools"; }
stage_end "recommended packages and test tools"

# The version the About box must give: the package's own, and the KiCad version the tree says it is based on.
about_versions=
if [ -n "${deb_of[kictium]:-}" ]; then
    base=$(sed -n 's/^set( KICAD_SEMANTIC_VERSION "\([0-9]*\.[0-9]*\).*/\1/p' /repo/cmake/KiCadVersion.cmake)
    [ -n "$base" ] || fail "cannot read the KiCad version from cmake/KiCadVersion.cmake"
    about_versions="--version $(dpkg-deb -f "${deb_of[kictium]}" Version | cut -d~ -f1) --base-version $base"
fi

# The installed programs, in a home of their own, or in the one named
run_installed() { # [<home>]
    su tester -c "python3 /repo/tools/reckless/check_kictium_install.py --kictium-prefix $extracted/usr \
        --run-prefix /usr --run $demo $about_versions ${1:+--home $1}"
}
checks=/repo/packaging/linux/check_installed.py

# KiCad from its own archive, beside whatever is installed. A failure here is the archive's or the network's, and says
# so.
kicad_packages=(kicad kicad-symbols kicad-footprints kicad-templates kicad-demos)
install_kicad() {
    apt-get install -y -qq --no-install-recommends software-properties-common > /tmp/apt-kicad.log 2>&1 &&
        add-apt-repository -y "$kicad_ppa" >> /tmp/apt-kicad.log 2>&1 &&
        apt-get install -y -qq --no-install-recommends "${kicad_packages[@]/%/=$kicad_version*}" \
            >> /tmp/apt-kicad.log 2>&1 ||
        { tail -30 /tmp/apt-kicad.log
          echo "test-debs: could not fetch KiCad $kicad_version from $kicad_ppa: nothing is said about the packages"
          exit 1; }
}

useradd -m tester
demo=
demo_project=/usr/share/kictium/demos/pic_programmer
[ -n "${deb_of[kictium-demos]:-}" ] ||
    { demo='--demo /repo/demos/pic_programmer'; demo_project=/repo/demos/pic_programmer; }
# A bill of materials as the netlist dialog's XSLT generators make one. In a home and folder that are thrown away.
bill_of_materials() {
    rm -rf /tmp/bom
    install -d -o tester /tmp/bom
    su tester -c "HOME=/tmp/bom python3 $checks bom $demo_project /tmp/bom"
}
# The command line program with German chosen, as Preferences writes it: a report cannot go into a file as if it were a
# folder, which wxWidgets says in its own words, and the count of violations is Kictium's.
localedef -i de_DE -f UTF-8 de_DE.UTF-8 || fail "cannot make the German locale the translations are tried with"
translations() {
    rm -rf /tmp/translations
    install -d -o tester /tmp/translations /tmp/translations/config
    cp "$demo_project"/pic_programmer.kicad_p{cb,ro} /tmp/translations/
    chown tester /tmp/translations/pic_programmer.kicad_p{cb,ro}
    local run="cd /tmp/translations && HOME=/tmp/translations KICAD_CONFIG_HOME=/tmp/translations/config"
    run="$run LANG=de_DE.UTF-8 /usr/bin/kictium-cli"
    # the first run makes the settings' folder of this version
    su tester -c "$run version" > /dev/null || { fail "kictium-cli version"; return 1; }
    local settings
    settings=$(ls -d /tmp/translations/config/*/ | head -1)
    printf '{ "system": { "language": "Deutsch" } }\n' > "${settings}kicad_common.json"
    : > /tmp/translations/not-a-folder
    su tester -c "$run pcb drc -o drc.txt pic_programmer.kicad_pcb" > /tmp/translations/drc.log 2>&1 || true
    su tester -c "$run pcb drc -o not-a-folder/drc.txt pic_programmer.kicad_pcb" > /tmp/translations/wx.log 2>&1 || true
    python3 $checks translated /usr/share/kictium/internat/de/kicad.mo 'Found %d violations\n' \
        /tmp/translations/drc.log || fail "Kictium's own messages are not translated"
    python3 $checks translated /usr/share/locale/de/LC_MESSAGES/wxstd-3.2.mo "Directory '%s' couldn't be created" \
        /tmp/translations/wx.log || fail "wxWidgets' messages are not translated: is wx3.2-i18n recommended?"
}

if [ "$mode" = prove ]; then
    . /repo/packaging/linux/prove-checks.sh
    exit 0
fi

if [ -n "${deb_of[kictium]:-}" ]; then
    run_installed || fail "check_kictium_install.py"
    python3 $checks libraries /tmp/files-kictium "$extracted/usr/share/doc/kictium/THIRD-PARTY-LICENSES.txt" ||
        fail "the third-party list"
    bill_of_materials || fail "the bill of materials"
    translations
    for entry in /usr/share/applications/com.recklesstechnology.kictium*.desktop; do
        desktop-file-validate "$entry" || fail "desktop-file-validate $entry"
    done
    echo "-- appstreamcli (reported, not a failure)"
    appstreamcli validate --no-net /usr/share/metainfo/com.recklesstechnology.kictium*.xml || true
fi
dpkg --verify "${!deb_of[@]}" | grep . && fail "installed files differ from the packages" || true
stage_end "the programs"

# ---- what installing changes ----------------------------------------------------------------------------------------

# The dependencies are in place, so an install of the package alone may make its own files and nothing else.
if [ -n "${deb_of[kictium]:-}" ]; then
    apt-get remove -y -qq kictium > /tmp/apt-again.log 2>&1 || fail "apt cannot remove kictium"
    python3 $checks snapshot /tmp/before.json
    # without Recommends: what those bring in is the distribution's, not the package's
    apt-get install -y -qq --no-install-recommends "${deb_of[kictium]}" >> /tmp/apt-again.log 2>&1 ||
        fail "apt cannot install kictium again"
    python3 $checks snapshot /tmp/after.json
    python3 $checks changed /tmp/before.json /tmp/after.json /tmp/files-kictium || fail "installing kictium"
    stage_end "installing changes nothing else"
fi

# ---- the stock libraries, read by the program -----------------------------------------------------------------------

if [ -n "${deb_of[kictium]:-}" ] && [ -n "${deb_of[kictium-libraries]:-}" ]; then
    su tester -c "bash /repo/packaging/linux/test-libraries.sh ${deb_of[kictium-3dmodels]:+--with-3dmodels}" ||
        fail "the stock libraries"
    stage_end "the stock libraries"
fi

# ---- which program opens a file -------------------------------------------------------------------------------------

# A file of each type Kictium and KiCad both open, and the launcher a desktop (asked through GIO, as GNOME asks) starts
# for it. A text editor, an archive program and a program for text and JSON (as a web browser is) are installed too:
# none of them may take these files from Kictium.
kinds=(kicad_pro kicad_sch kicad_pcb gbr drl gbrjob)
declare -A kictium_opens=([kicad_pro]=com.recklesstechnology.kictium.desktop
    [kicad_sch]=com.recklesstechnology.kictium.sch.desktop [kicad_pcb]=com.recklesstechnology.kictium.pcb.desktop
    [gbr]=com.recklesstechnology.kictium.gbr.desktop [drl]=com.recklesstechnology.kictium.gbr.desktop
    [gbrjob]=com.recklesstechnology.kictium.gbr.desktop)
declare -A kicad_opens=([kicad_pro]=org.kicad.kicad.desktop [kicad_sch]=org.kicad.eeschema.desktop
    [kicad_pcb]=org.kicad.pcbnew.desktop [gbr]=org.kicad.gerbview.desktop [drl]=org.kicad.gerbview.desktop
    [gbrjob]=org.kicad.gerbview.desktop)

file_type_setup() {
    apt-get install -y -qq --no-install-recommends libglib2.0-bin gnome-text-editor file-roller \
        > /tmp/apt-types.log 2>&1 || { tail -30 /tmp/apt-types.log; fail "apt cannot install the editors"; }
    printf '[Desktop Entry]\nType=Application\nName=Browser\nExec=true %%f\nMimeType=text/plain;application/json;\n' \
        > /usr/share/applications/aaa.browser.desktop
    update-desktop-database -q
    install -d -o tester /tmp/types
    printf '{}\n' > /tmp/types/x.kicad_pro
    printf '(kicad_sch (version 1))\n' > /tmp/types/x.kicad_sch
    printf '(kicad_pcb (version 1))\n' > /tmp/types/x.kicad_pcb
    printf 'G04 x*\n%%FSLAX26Y26*%%\n' > /tmp/types/x.gbr
    printf 'M48\nMETRIC\n' > /tmp/types/x.drl
    printf '{ "Header": {} }\n' > /tmp/types/x.gbrjob
}
content_type() { su tester -c "gio info -a standard::content-type /tmp/types/x.$1" | sed -n 's/.*content-type: //p'; }

# check_file_types <when> <name of the table of expected launchers> [<kind>=<launcher>...]
check_file_types() {
    local when=$1 kind type offered got wanted
    local -n table=$2
    shift 2
    local -A expected=()
    for kind in "${kinds[@]}"; do expected[$kind]=${table[$kind]}; done
    for got in "$@"; do expected[${got%%=*}]=${got#*=}; done

    for kind in "${kinds[@]}"; do
        type=$(content_type "$kind")
        offered=$(su tester -c "gio mime $type" 2>&1)
        got=$(echo "$offered" | sed -n '1s/.*: //p')
        wanted=${expected[$kind]}
        [ "$got" = "$wanted" ] || fail "$when: .$kind ($type) opens with ${got:-nothing}, not $wanted"
        echo "$offered" | grep -q "${kictium_opens[$kind]}" || fail "$when: Kictium is not offered for .$kind ($type)"
    done
    stage_end "file types: $when"
}

if [ -n "${deb_of[kictium]:-}" ]; then
    file_type_setup
    check_file_types "Kictium alone" kictium_opens
fi

# ---- beside KiCad's own packages ------------------------------------------------------------------------------------

if [ -n "${deb_of[kictium]:-}" ]; then
    # KiCad with its libraries, templates and demos (not its 3D models, which share no directory and are gigabytes).
    # apt refuses a file two packages hold, and dpkg --verify sees one either of them overwrote or removed.
    install_kicad
    echo "KiCad $(dpkg-query -W -f '${Version}' kicad) from $kicad_ppa"
    files_of() { dpkg -L "$@" | while IFS= read -r path; do [ -d "$path" ] || echo "$path"; done | sort -u; }
    common=$(comm -12 <(files_of "${!deb_of[@]}") <(files_of "${kicad_packages[@]}"))
    [ -z "$common" ] || fail "files in both Kictium's and KiCad's packages: $(echo "$common" | head -10)"
    changed=$(dpkg --verify "${!deb_of[@]}" "${kicad_packages[@]}")
    [ -z "$changed" ] || fail "files changed by installing both: $(echo "$changed" | head -10)"
    su tester -c 'kicad-cli version && kictium-cli version' || fail "one of the two command line programs does not run"
    stage_end "beside KiCad"

    # KiCad opens a project of its own, and reads what Kictium saved of it; Kictium then runs in the home that holds
    # KiCad's settings and must leave them as they are.
    install -d -o tester /tmp/kicad
    cp -r /usr/share/kicad/demos/pic_programmer /tmp/kicad/demo
    chown -R tester /tmp/kicad
    su tester -c "python3 $checks kicad-starts /tmp/kicad/demo /tmp/kicad" || fail "KiCad beside Kictium"
    su tester -c "python3 $checks round-trip /usr/share/kicad/demos/pic_programmer /tmp/kicad" ||
        fail "KiCad and a project Kictium saved"
    run_installed /home/tester || fail "Kictium in a home with KiCad's settings"
    stage_end "KiCad beside Kictium"

    # An installed KiCad keeps its files, in whichever order the two were installed, and Kictium is offered (#1190).
    check_file_types "KiCad installed after Kictium" kicad_opens
    apt-get remove -y -qq kictium > /tmp/apt-again.log 2>&1 || fail "apt cannot remove kictium beside KiCad"
    apt-get install -y -qq /debs/kictium_*.deb >> /tmp/apt-again.log 2>&1 ||
        fail "apt cannot install kictium after KiCad"
    check_file_types "Kictium installed after KiCad" kicad_opens

    # What the user chose stands.
    type=$(content_type kicad_pcb)
    su tester -c "gio mime $type ${kictium_opens[kicad_pcb]}" > /dev/null
    check_file_types "Kictium chosen for boards" kicad_opens kicad_pcb="${kictium_opens[kicad_pcb]}"
    rm -f /home/tester/.config/mimeapps.list

    # gerbv keeps its Gerber and drill files.
    apt-get install -y -qq --no-install-recommends gerbv > /tmp/apt-gerbv.log 2>&1 || fail "apt cannot install gerbv"
    check_file_types "gerbv installed" kicad_opens gbr=gerbv.desktop drl=gerbv.desktop
    apt-get remove -y -qq gerbv > /tmp/apt-gerbv.log 2>&1 || fail "apt cannot remove gerbv"

    apt-get remove -y -qq "${kicad_packages[@]}" > /tmp/apt-kicad.log 2>&1 || fail "apt cannot remove KiCad"
    check_file_types "KiCad removed" kictium_opens
    apt-get install -y -qq --no-install-recommends "${kicad_packages[@]/%/=$kicad_version*}" \
        > /tmp/apt-kicad.log 2>&1 || fail "apt cannot install KiCad again"
fi

apt-get remove -y -qq "${!deb_of[@]}" > /tmp/apt-remove.log 2>&1 || fail "apt cannot remove the packages"
left=$(find /usr /etc /opt /var/lib /var/cache -iname '*kictium*' ! -path '/var/lib/apt/*' ! -path '/var/lib/dpkg/*' \
    ! -path '/var/cache/apt/*' 2> /dev/null || true)
[ -z "$left" ] || fail "removal left: $(echo "$left" | head -20)"
while IFS= read -r file; do
    [ ! -e "/$file" ] && [ ! -L "/$file" ] || fail "removal left /$file"
done < <(cat /tmp/files-* | head -100000)
if [ -n "${deb_of[kictium]:-}" ]; then
    changed=$(dpkg --verify "${kicad_packages[@]}")
    [ -z "$changed" ] || fail "removing Kictium changed KiCad's files: $(echo "$changed" | head -10)"
    su tester -c "python3 $checks kicad-starts /tmp/kicad/demo /tmp/kicad" ||
        fail "KiCad does not open its files once Kictium is removed"
fi
stale=$(grep -sl -i kictium /usr/share/applications/mimeinfo.cache /usr/share/mime/globs2 /usr/share/mime/icons \
    /usr/share/mime/generic-icons /usr/share/icons/hicolor/icon-theme.cache || true)
[ -z "$stale" ] || fail "caches still name Kictium after removal: $stale"
stage_end "removal"
echo "test-debs: passed"

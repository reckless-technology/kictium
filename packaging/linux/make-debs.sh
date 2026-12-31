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
# One command from a clean checkout to the Linux package of the program, on the Ubuntu release it is for (24.04 and
# what is based on it, amd64), with install-deps.sh run first.
#
#   packaging/linux/make-debs.sh [--build-dir <dir>] [--out <dir>] [--jobs <n>] [--skip-build]
#
#   --build-dir   the build tree, configured here if it is not yet (default: build/deb)
#   --out         where the .deb files are written (default: <build-dir>/packages)
#   --jobs        parallel compile jobs (default: the number of processors)
#   --skip-build  package an already built tree as it is
#
# The compiler is CC and CXX if set, else clang-20; ccache is used when it is there. Depends is worked out from the
# installed binaries (dpkg-shlibdeps), plus what is loaded at run time and so not linked; each of those is listed below
# with its reason. packaging/linux/test-debs.sh proves a package in a clean container.
set -euo pipefail
umask 022

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
build=$root/build/deb
out=
jobs=$(nproc)
do_build=yes
while [ $# -gt 0 ]; do
    case "$1" in
    --build-dir) build=$2; shift 2 ;;
    --out) out=$2; shift 2 ;;
    --jobs) jobs=$2; shift 2 ;;
    --skip-build) do_build=no; shift ;;
    *) sed -n '/^# One command/,/^# with its reason/p' "$0" >&2; exit 2 ;;
    esac
done
for tool in cmake ninja dpkg-deb dpkg-shlibdeps strip git; do
    command -v "$tool" > /dev/null || { echo "make-debs.sh: $tool is not on the PATH" >&2; exit 1; }
done
. "$here/deb-functions.sh"
multiarch=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
[ "$multiarch" = x86_64-linux-gnu ] || { echo "make-debs.sh: only amd64 is packaged" >&2; exit 1; }

if [ "$do_build" = yes ]; then
    if [ ! -f "$build/CMakeCache.txt" ]; then
        launcher=()
        if command -v ccache > /dev/null; then
            launcher=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
        fi
        flags='-O2 -g1 -DNDEBUG'
        case "${CXX:-clang++-20}" in *clang*) flags="$flags -Xclang -fno-pch-timestamp" ;; esac
        # RelWithDebInfo is what CI builds and tests; the debug information is stripped from the package. The
        # translations' default place is KiCad's own (share/kicad/internat), where Kictium does not look and a KiCad
        # package keeps its files, so it is given here.
        cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr \
            -DCMAKE_C_COMPILER="${CC:-clang-20}" -DCMAKE_CXX_COMPILER="${CXX:-clang++-20}" "${launcher[@]}" \
            "-DCMAKE_C_FLAGS_RELWITHDEBINFO=$flags" "-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=$flags" \
            -DKICAD_VERSION_EXTRA=reckless -DKICAD_BUILD_I18N=ON -DKICAD_BUILD_QA_TESTS=OFF \
            -DKICAD_I18N_PATH:STRING=share/kictium/internat
    fi
    cmake --build "$build" --parallel "$jobs"
fi
for setting in 'CMAKE_INSTALL_PREFIX:PATH=/usr' 'KICAD_I18N_PATH:STRING=share/kictium/internat' \
    'KICAD_VERSION_EXTRA:STRING=reckless' 'KICAD_BUILD_I18N:BOOL=ON'; do
    name=${setting%%:*}
    grep -qE "^$name:[A-Z]+=${setting#*=}$" "$build/CMakeCache.txt" ||
        { echo "make-debs.sh: $build is not configured with $name=${setting#*=}: use a tree of its own" >&2; exit 1; }
done

# The Debian version. A build with no version mark behind it sorts below every release: 0.0.N~untagged.
kictium_version=$(cmake -DSRC_PATH="$root" -P "$here/version.cmake" 2>&1 | tail -1)
[[ "$kictium_version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-untagged|-unknown)?$ ]] ||
    { echo "make-debs.sh: cannot read the version: $kictium_version" >&2; exit 1; }
version=${kictium_version/-/\~}
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(git -C "$root" log -1 --format=%ct 2> /dev/null || date +%s)}

out=${out:-$build/packages}
mkdir -p "$out"
out=$(cd "$out" && pwd)
build=$(cd "$build" && pwd)
work=$(mktemp -d "$build/deb-stage.XXXXXX")
trap 'rm -rf "$work"' EXIT
chmod 0755 "$work"

# dpkg-shlibdeps reads debian/<package>/ as the package being made, so its own libraries are not looked up.
stage=$work/debian/kictium
mkdir -p "$stage"
DESTDIR="$stage" cmake --install "$build" > "$out/kictium-install.log"

documents=$stage/usr/share/doc/kictium
cat > "$documents/copyright" <<COPYRIGHT
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: Kictium
Upstream-Contact: Jonny Reckless <hello@recklesstechnology.com>
Source: https://github.com/reckless-technology/kictium

Files: *
Copyright: The KiCad Developers and Reckless Technology (see /usr/share/doc/kictium/NOTICE)
License: GPL-3
 Kictium is a modified KiCad, licensed as a whole under the GNU General Public License version 3 only; on Debian
 systems its text is in /usr/share/common-licenses/GPL-3. SOURCE-OFFER.txt here says where the source is, and
 THIRD-PARTY-LICENSES.txt lists the parts that have licenses of their own.
COPYRIGHT

elves=()
while IFS= read -r -d '' file; do
    if [ "$(head -c 4 "$file" | od -An -c | tr -d ' ')" = '177ELF' ]; then
        strip --strip-unneeded "$file"
        elves+=("${file#"$work/"}")
    fi
done < <(find "$stage" -type f -print0)
normalize_modes "$stage"

mkdir -p "$work/debian"
printf 'Source: kictium\n\nPackage: kictium\nArchitecture: amd64\n' > "$work/debian/control"
shlibs=$(cd "$work" && dpkg-shlibdeps -O "-ldebian/kictium/usr/lib/$multiarch/kictium" \
    "${elves[@]/#/-e}" 2> "$out/kictium-shlibdeps.log" | sed -n 's/^shlibs:Depends=//p')
[ -n "$shlibs" ] || { cat "$out/kictium-shlibdeps.log" >&2; echo "make-debs.sh: no dependencies found" >&2; exit 1; }

# Loaded or run while the program works, so no binary names them:
runtime=(
    libngspice0      # the simulator loads libngspice.so.0 when it is first used (sch/sim/ngspice.cpp)
    ngspice          # ngspice's code models and start-up script, without which many circuits do not simulate
    python3          # plug-ins and the scripts in share/kictium/plugins run with /usr/bin/python3
    python3-venv     # each plug-in gets a virtual environment of its own, filled with pip
    librsvg2-common  # GTK draws SVG icons (the file-type and application icons) through this loader
)
recommended=(
    xsltproc         # the netlist and bill of materials generators written in XSLT
    xdg-utils        # opening a datasheet or a folder in the desktop's program
    libglx-mesa0     # OpenGL, where no other driver provides it
    libvulkan1       # the Vulkan renderer, loaded when it is used
)
depends=$shlibs
for package in "${runtime[@]}"; do
    case ", $depends," in
    *", $package,"* | *", $package "*) ;;
    *) depends="$depends, $package" ;;
    esac
done
recommends=$(printf '%s, ' "${recommended[@]}")
recommends=${recommends%, }

write_control "$stage" kictium amd64 <<CONTROL
Depends: $depends
Recommends: $recommends, kictium-libraries
Description: electronic schematic and PCB design
 Kictium draws schematics, simulates circuits and lays out printed circuit boards,
 with a 3D view of the board and the usual manufacturing outputs. It is a free program
 derived from KiCad, reads and writes KiCad's files, and installs beside KiCad.
CONTROL
make_deb "$stage" kictium amd64
echo "Depends: $depends"

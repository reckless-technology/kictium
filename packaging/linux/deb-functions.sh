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

# The parts the package scripts share. The caller sets version, out, jobs and SOURCE_DATE_EPOCH.

# Directories and programs 0755, everything else 0644, whatever the machine's umask and the sources' modes were.
normalize_modes() { # <stage>
    find "$1" -type d -exec chmod 0755 {} +
    find "$1" -type f -perm -u+x -exec chmod 0755 {} +
    find "$1" -type f ! -perm -u+x -exec chmod 0644 {} +
}

# Writes DEBIAN/control: the fields every package shares, then the ones on stdin.
write_control() { # <stage> <package> <architecture>
    mkdir -p "$1/DEBIAN"
    {
        printf 'Package: %s\nVersion: %s\nArchitecture: %s\n' "$2" "$version" "$3"
        printf 'Maintainer: Jonny Reckless <hello@recklesstechnology.com>\n'
        printf 'Installed-Size: %s\n' "$(du -sk --apparent-size --exclude=DEBIAN "$1" | cut -f1)"
        printf 'Section: electronics\nPriority: optional\nHomepage: https://recklesstechnology.com\n'
        cat
    } > "$1/DEBIAN/control"
}

# md5sums, one time for every file, and the package: $out/<package>_<version>_<architecture>.deb.
make_deb() { # <stage> <package> <architecture>
    local deb=$out/${2}_${version}_$3.deb
    (cd "$1" && find . -type f ! -path './DEBIAN/*' -printf '%P\0' | sort -z | xargs -0 md5sum > DEBIAN/md5sums)
    chmod 0644 "$1/DEBIAN/md5sums" "$1/DEBIAN/control"
    find "$1" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
    dpkg-deb --root-owner-group -Zxz --threads-max="$jobs" --build "$1" "$deb" > /dev/null
    echo "wrote $deb ($(du -h "$deb" | cut -f1))"
}

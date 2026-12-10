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
# Check that whole files are formatted as the tree's _clang-format says, with the one pinned clang-format: every file
# .gitattributes marks format.clang-format-kicad, or with --staged the staged version of each staged one (the
# pre-commit hook). Whole files, not changed lines: formatting a range that covers part of an aligned block can come out
# aligned differently from the whole file, so a changed-lines check and a whole-tree check would disagree (#567).
#
# Usage: tools/check_format_tree.sh [--staged]
# Exits 0 when every file is formatted, 1 when one is not (each is listed), 2 on the wrong clang-format, 3 when the check
# itself fails.

set -euo pipefail

readonly pinned_version=23.1.5
readonly format_attribute=format.clang-format-kicad

is_staged=false
case "${1:-}" in
    "") ;;
    --staged) is_staged=true ;;
    *) echo "usage: $0 [--staged]" >&2; exit 2 ;;
esac

cd "$(git rev-parse --show-toplevel)"

version="$(clang-format --version 2>/dev/null || true)"
if [[ "${version}" != *"clang-format version ${pinned_version}"* ]]; then
    echo "error: the format check needs clang-format ${pinned_version} (pip install clang-format==${pinned_version});" \
         "found: ${version:-none}" >&2
    exit 2
fi

# The files the attribute selects, NUL-separated
list_files() {
    if [[ "${is_staged}" == true ]]; then
        git diff --cached --name-only --diff-filter=ACM -z
    else
        git ls-files -z
    fi |
        git check-attr -z --stdin "${format_attribute}" |
        while IFS= read -r -d '' path && IFS= read -r -d '' attribute && IFS= read -r -d '' value; do
            if [[ "${value}" == set ]]; then
                printf '%s\0' "${path}"
            fi
        done
}

# A file is formatted when clang-format gives it back unchanged. A file clang-format refuses to read gives back nothing,
# so it is listed too, beside clang-format's own message: the check is never silent about a file it could not check.
check_file() {
    local path=$1
    if [[ "${is_staged}" == true ]]; then
        cmp -s <(git show ":${path}" | clang-format --style=file --assume-filename="${path}") <(git show ":${path}")
    else
        cmp -s <(clang-format --style=file "${path}") "${path}"
    fi
}

# One clang-format for a whole batch of files in the tree (a process per file costs minutes under Git for Windows'
# bash); only a batch it fails, whether on a file it would change or one it cannot read, is checked file by file
check_batch() {
    if [[ "${is_staged}" == false ]] && clang-format --style=file --dry-run --Werror "$@" > /dev/null 2>&1; then
        return
    fi
    local path
    for path; do
        check_file "${path}" || echo "${path}"
    done
}
export -f check_file check_batch
export is_staged

# The list is captured by a command substitution, not read from a process substitution: neither pipefail nor set -e
# sees a failure inside a process substitution, so a failed listing, xargs or batch would read as "no unformatted
# files" (#585). getconf, not nproc, which macOS lacks without GNU coreutils.
job_count="$(getconf _NPROCESSORS_ONLN)"
if ! unformatted_list="$(list_files | xargs -0 -r -n 50 -P "${job_count}" bash -c 'check_batch "$@"' check | sort)"
then
    echo "error: the format check could not run to the end, so nothing is known about the files' formatting" >&2
    exit 3
fi

unformatted=()
while IFS= read -r path; do
    if [[ -n "${path}" ]]; then
        unformatted+=( "${path}" )
    fi
done <<< "${unformatted_list}"

if (( ${#unformatted[@]} == 0 )); then
    exit 0
fi

echo "error: ${#unformatted[@]} file(s) not formatted with clang-format ${pinned_version} and the tree's _clang-format:"
printf '    %s\n' "${unformatted[@]}"
echo "Format each whole file: clang-format -i --style=file <file>..."
exit 1

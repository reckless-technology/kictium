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

# Delete all but the newest of the Actions caches saved on reckless/main whose key starts with a prefix, so that a run
# per push does not pile up multi-gigabyte entries against the repository's 10 GB cache budget (RECKLESS.md, "CI").
# Used by the push run on reckless/main after it has saved its caches; needs GH_TOKEN and the actions: write permission.
#
#   prune-caches.sh <key prefix>...
set -u

for prefix in "$@"; do
    gh cache list --repo "$GITHUB_REPOSITORY" --ref refs/heads/reckless/main --key "$prefix" --limit 100 \
        --json id,key,createdAt --jq 'sort_by(.createdAt) | reverse | .[1:] | .[] | "\(.id) \(.key)"' |
    while read -r id key; do
        echo "deleting superseded cache $key"
        gh cache delete "$id" --repo "$GITHUB_REPOSITORY" || true
    done
done

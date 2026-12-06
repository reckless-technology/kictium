#
#  This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
#  Copyright Reckless Technology.
#
#  This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
#  License as published by the Free Software Foundation, version 3 of the License.
#
#  This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
#  warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
#  details.
#
#  You should have received a copy of the GNU General Public License along with this program.  If not, see
#  <https://www.gnu.org/licenses/>.
#
#  SPDX-License-Identifier: GPL-3.0-only
#

# Where the Corresponding Source of this build is, for the written offer (GPLv3 section 6(d)): a URL that exists for
# every build.  A build that sits exactly on a release tag (vMAJOR.MINOR.BUILD, which the release workflow adds) names
# that tag.  Any other build, including one that is some commits after a mark (v0.1 and a build number), names its
# exact commit, since no tag of its own version exists.  The word "untagged" never appears in a URL.
#
# Input:  SRC_PATH, the git work tree; KICTIUM_SOURCE_URL, the repository.
#         For tests only: KICTIUM_FAKE_EXACT_TAG and KICTIUM_FAKE_COMMIT stand for the output of
#         `git describe --exact-match` and `git rev-parse HEAD`.
# Output: KICTIUM_SOURCE_REFERENCE ("tag v1.0.3" or "commit <sha>"), KICTIUM_SOURCE_TREE_URL,
#         KICTIUM_SOURCE_ARCHIVE_URL and KICTIUM_SOURCE_RELEASE_URL.  With no git (a source archive) the reference is
#         the repository's release list, which names the tag of the archive.
# Run as a script (cmake -P) it prints the four values, one per line.

set( KICTIUM_EXACT_TAG "" )
set( KICTIUM_COMMIT "" )

if( DEFINED KICTIUM_FAKE_EXACT_TAG OR DEFINED KICTIUM_FAKE_COMMIT )
    set( KICTIUM_EXACT_TAG "${KICTIUM_FAKE_EXACT_TAG}" )
    set( KICTIUM_COMMIT "${KICTIUM_FAKE_COMMIT}" )
else()
    find_package( Git )

    if( GIT_FOUND )
        execute_process(
            COMMAND ${GIT_EXECUTABLE} -c safe.directory=* describe --tags --exact-match --match "v[0-9]*.[0-9]*.[0-9]*"
            WORKING_DIRECTORY ${SRC_PATH}
            OUTPUT_VARIABLE KICTIUM_EXACT_TAG ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE )
        execute_process(
            COMMAND ${GIT_EXECUTABLE} -c safe.directory=* rev-parse HEAD
            WORKING_DIRECTORY ${SRC_PATH}
            OUTPUT_VARIABLE KICTIUM_COMMIT ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE )
    endif()
endif()

set( KICTIUM_SOURCE_RELEASE_URL "${KICTIUM_SOURCE_URL}/releases" )

if( KICTIUM_EXACT_TAG MATCHES "^v[0-9]+\\.[0-9]+\\.[0-9]+$" )
    set( KICTIUM_SOURCE_REFERENCE "tag ${KICTIUM_EXACT_TAG}" )
    set( KICTIUM_SOURCE_TREE_URL "${KICTIUM_SOURCE_URL}/tree/${KICTIUM_EXACT_TAG}" )
    set( KICTIUM_SOURCE_ARCHIVE_URL "${KICTIUM_SOURCE_URL}/archive/refs/tags/${KICTIUM_EXACT_TAG}.tar.gz" )
    set( KICTIUM_SOURCE_RELEASE_URL "${KICTIUM_SOURCE_URL}/releases/tag/${KICTIUM_EXACT_TAG}" )
elseif( KICTIUM_COMMIT MATCHES "^[0-9a-f]+$" )
    set( KICTIUM_SOURCE_REFERENCE "commit ${KICTIUM_COMMIT}" )
    set( KICTIUM_SOURCE_TREE_URL "${KICTIUM_SOURCE_URL}/tree/${KICTIUM_COMMIT}" )
    set( KICTIUM_SOURCE_ARCHIVE_URL "${KICTIUM_SOURCE_URL}/archive/${KICTIUM_COMMIT}.tar.gz" )
else()
    set( KICTIUM_SOURCE_REFERENCE "the tag of this release" )
    set( KICTIUM_SOURCE_TREE_URL "${KICTIUM_SOURCE_URL}/releases" )
    set( KICTIUM_SOURCE_ARCHIVE_URL "${KICTIUM_SOURCE_URL}/releases" )
endif()

if( CMAKE_SCRIPT_MODE_FILE )
    message( "${KICTIUM_SOURCE_REFERENCE}\n${KICTIUM_SOURCE_TREE_URL}\n${KICTIUM_SOURCE_ARCHIVE_URL}"
             "\n${KICTIUM_SOURCE_RELEASE_URL}" )
endif()

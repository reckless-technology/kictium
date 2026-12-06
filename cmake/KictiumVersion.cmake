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

# The Kictium product version, kept apart from the KiCad base version (docs/reckless/kictium-release.md, section 5).
#
# MAJOR.MINOR come from the newest tag of the form vMAJOR.MINOR (v1.0) that can be reached from HEAD, and BUILD is the
# number of commits since that tag, so v1.0 with 57 commits after it is 1.0.57. A release tag with three components
# (v1.0.57) is not a mark and is skipped, and so is every tag without the v: those are upstream's, and they give the
# KiCad base version in CreateGitVersionHeader.cmake, which never sees the tags matched here.
#
# Input:  SRC_PATH, the git work tree.
# Output: KICTIUM_VERSION_MAJOR, KICTIUM_VERSION_MINOR, KICTIUM_VERSION_BUILD, KICTIUM_VERSION (for example 1.0.57)
#         and KICTIUM_VERSION_STATE, which is "tagged", "untagged" (no mark reachable) or "unknown" (no git).
#
# With no mark reachable the version is 0.0.<number of commits>-untagged, and with no git history at all, as in a
# source archive, 0.0.0-unknown. Both say so when the file is run.

find_package( Git )

# A checkout owned by another user (a CI workspace, a Windows build tree) makes git refuse with "dubious ownership"
# and every call below fail, leaving the version "unknown"; safe.directory=* on the command line lets it answer.

set( KICTIUM_VERSION_MAJOR 0 )
set( KICTIUM_VERSION_MINOR 0 )
set( KICTIUM_VERSION_BUILD 0 )
set( KICTIUM_VERSION_STATE "unknown" )

if( GIT_FOUND )
    set( _kictium_saved_lc_all "$ENV{LC_ALL}" )
    set( ENV{LC_ALL} C )

    execute_process(
        COMMAND ${GIT_EXECUTABLE} -c safe.directory=* describe --tags --long --match "v[0-9]*.[0-9]*" --exclude "v*.*.*"
        WORKING_DIRECTORY ${SRC_PATH}
        OUTPUT_VARIABLE _kictium_describe
        ERROR_VARIABLE _kictium_describe_error
        RESULT_VARIABLE _kictium_describe_result
        OUTPUT_STRIP_TRAILING_WHITESPACE )

    execute_process(
        COMMAND ${GIT_EXECUTABLE} -c safe.directory=* rev-list --count HEAD
        WORKING_DIRECTORY ${SRC_PATH}
        OUTPUT_VARIABLE _kictium_commit_count
        ERROR_QUIET
        RESULT_VARIABLE _kictium_commit_count_result
        OUTPUT_STRIP_TRAILING_WHITESPACE )

    set( ENV{LC_ALL} "${_kictium_saved_lc_all}" )

    # The describe output is vMAJOR.MINOR-COMMITS-gHASH.
    if( _kictium_describe_result EQUAL 0
            AND _kictium_describe MATCHES "^v([0-9]+)\\.([0-9]+)-([0-9]+)-g[0-9a-f]+$" )
        set( KICTIUM_VERSION_MAJOR ${CMAKE_MATCH_1} )
        set( KICTIUM_VERSION_MINOR ${CMAKE_MATCH_2} )
        set( KICTIUM_VERSION_BUILD ${CMAKE_MATCH_3} )
        set( KICTIUM_VERSION_STATE "tagged" )
    elseif( _kictium_commit_count_result EQUAL 0 AND _kictium_commit_count MATCHES "^[0-9]+$" )
        set( KICTIUM_VERSION_BUILD ${_kictium_commit_count} )
        set( KICTIUM_VERSION_STATE "untagged" )
    endif()
endif()

set( KICTIUM_VERSION "${KICTIUM_VERSION_MAJOR}.${KICTIUM_VERSION_MINOR}.${KICTIUM_VERSION_BUILD}" )

if( KICTIUM_VERSION_STATE STREQUAL "untagged" )
    set( KICTIUM_VERSION "${KICTIUM_VERSION}-untagged" )
    message( STATUS "No Kictium version tag (vMAJOR.MINOR) is reachable from HEAD: the Kictium version is "
                    "${KICTIUM_VERSION}, with the number of commits as its build number." )
elseif( KICTIUM_VERSION_STATE STREQUAL "unknown" )
    set( KICTIUM_VERSION "${KICTIUM_VERSION}-unknown" )
    message( STATUS "Git cannot say what the Kictium version is: it is ${KICTIUM_VERSION}." )
else()
    message( STATUS "Kictium version ${KICTIUM_VERSION}" )
endif()

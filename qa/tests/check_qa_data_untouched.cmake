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

# Prove a test run left the QA data (qa/data) as git has it (#914): no file it does not track, ignored ones included,
# so the lock file a project leaves when a test loads it in place and never unloads it counts, and no tracked file
# changed. A test works on a copy (KI_TEST::SCOPED_TEMP_DIR). The snapshot runs before the tests and the comparison
# after them; an entry the comparison finds that the snapshot did not fails it. In CI the checkout starts clean, so
# the snapshot is empty there; locally, what was already there (a new test's data not yet added) is only reported.
#
# Usage: cmake -DMODE=snapshot|verify -DSOURCE_DIR=<source tree> -DGIT=<git> -DSNAPSHOT_FILE=<file>
#              -P check_qa_data_untouched.cmake

# A -P script starts with no policies set: without this, an older CMake reads IN_LIST and quoted operands in if() the
# pre-3.x way and stops with "Unknown arguments specified". The project's own minimum (non-MSVC)
cmake_minimum_required( VERSION 3.22 )

# Offenders that cannot be fixed yet: a regular expression over the "git status --porcelain" line, and the issue that
# fixes it. A match does not fail the check but is reported at every run. Keep this empty unless an issue is open.
set( KNOWN_EXCEPTIONS
)

# What a skipped check prints: the test's SKIP_REGULAR_EXPRESSION turns it into a skip, not a pass
set( SKIP_MARKER "QA data check skipped:" )

if( NOT SOURCE_DIR OR NOT SNAPSHOT_FILE OR NOT MODE )
    message( FATAL_ERROR "MODE, SOURCE_DIR and SNAPSHOT_FILE must be set" )
endif()

if( NOT GIT )
    message( "${SKIP_MARKER} git was not found when the build was configured" )
    return()
endif()

execute_process( COMMAND "${GIT}" -C "${SOURCE_DIR}" rev-parse --is-inside-work-tree
                 OUTPUT_VARIABLE is_work_tree OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET )

if( NOT is_work_tree STREQUAL "true" )
    message( "${SKIP_MARKER} ${SOURCE_DIR} is not a git work tree" )
    return()
endif()

execute_process( COMMAND "${GIT}" -C "${SOURCE_DIR}" status --porcelain --ignored --untracked-files=all -- qa/data
                 OUTPUT_VARIABLE status RESULT_VARIABLE status_result ERROR_VARIABLE status_error )

if( NOT status_result EQUAL 0 )
    message( FATAL_ERROR "git status failed in ${SOURCE_DIR}: ${status_error}" )
endif()

if( MODE STREQUAL "snapshot" )
    file( WRITE "${SNAPSHOT_FILE}" "${status}" )

    if( NOT status STREQUAL "" )
        message( WARNING "qa/data already holds what git does not have, before the tests (reported, not failed):\n"
                         "${status}" )
    endif()

    return()
endif()

if( NOT MODE STREQUAL "verify" )
    message( FATAL_ERROR "MODE must be snapshot or verify, not ${MODE}" )
endif()

if( NOT EXISTS "${SNAPSHOT_FILE}" )
    message( FATAL_ERROR "No snapshot at ${SNAPSHOT_FILE}: the qa_data_snapshot test did not run first" )
endif()

file( READ "${SNAPSHOT_FILE}" before )
string( REPLACE "\n" ";" before_lines "${before}" )
string( REPLACE "\n" ";" after_lines "${status}" )

set( new_lines "" )
set( excused_lines "" )

foreach( line ${after_lines} )
    if( line STREQUAL "" OR line IN_LIST before_lines )
        continue()
    endif()

    set( issue "" )
    set( remaining ${KNOWN_EXCEPTIONS} )

    while( remaining )
        list( POP_FRONT remaining pattern exception_issue )

        if( line MATCHES "${pattern}" )
            set( issue "${exception_issue}" )
            break()
        endif()
    endwhile()

    if( issue )
        string( APPEND excused_lines "${line}    (known, ${issue})\n" )
    else()
        string( APPEND new_lines "${line}\n" )
    endif()
endforeach()

if( NOT excused_lines STREQUAL "" )
    message( WARNING "The tests left these in qa/data, each a known exception with its issue:\n${excused_lines}" )
endif()

if( NOT new_lines STREQUAL "" )
    message( FATAL_ERROR "The tests left qa/data different from git's (porcelain status: ?? untracked, !! ignored, "
                         "M modified). A test loads or writes the QA data in place; it must work on a copy "
                         "(KI_TEST::SCOPED_TEMP_DIR):\n${new_lines}" )
endif()

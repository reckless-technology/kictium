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

# Fingerprint the committed QA settings directory (qa/data/config) so a test run can prove it left the files alone.
# The suites read these settings but must write to a temporary copy (see KI_TEST::SetMockConfigDir).
#
# Usage: cmake -DMODE=snapshot|verify -DCONFIG_DIR=<qa/data/config> -DSNAPSHOT_FILE=<file> -P check_qa_config_unchanged.cmake

if( NOT CONFIG_DIR OR NOT SNAPSHOT_FILE OR NOT MODE )
    message( FATAL_ERROR "MODE, CONFIG_DIR and SNAPSHOT_FILE must be set" )
endif()

file( GLOB_RECURSE config_files LIST_DIRECTORIES false RELATIVE "${CONFIG_DIR}" "${CONFIG_DIR}/*" )
list( SORT config_files )

set( fingerprint "" )

foreach( relative_path ${config_files} )
    file( SHA256 "${CONFIG_DIR}/${relative_path}" file_hash )
    string( APPEND fingerprint "${file_hash}  ${relative_path}\n" )
endforeach()

if( MODE STREQUAL "snapshot" )
    file( WRITE "${SNAPSHOT_FILE}" "${fingerprint}" )
elseif( MODE STREQUAL "verify" )
    file( READ "${SNAPSHOT_FILE}" expected )

    if( NOT expected STREQUAL fingerprint )
        message( FATAL_ERROR "The tests changed the committed QA settings under ${CONFIG_DIR}.\n"
                             "Before:\n${expected}\nAfter:\n${fingerprint}" )
    endif()
else()
    message( FATAL_ERROR "MODE must be snapshot or verify, not ${MODE}" )
endif()

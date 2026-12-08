# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright (C) 2014-2019 KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 2
# of the License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

include( KiCadQABuildUtils )

# Puts the folders of the build's shared libraries (kicommon, kigal and the rest) on the PATH of a test, which is how a
# Windows executable finds them: it is built in its own folder, away from the DLLs, and without this it fails to start
# with 0xc0000135 and a modal "System Error" box that only a person can close. For the tests that need nothing else of
# setup_qa_env (that macro does this too). Elsewhere it changes nothing but the library lookup, which is the RPATH's.
function( setup_qa_dll_path )
    foreach( test_name ${ARGN} )
        set( dll_path_modification
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/kicad/"
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/common/"
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/api/"
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/common/gal/"
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/pcb/"
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/sch/"
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/fp/" )

        if( MSVC )
            if( CMAKE_BUILD_TYPE STREQUAL "Debug" )
                list( PREPEND dll_path_modification
                    "PATH=path_list_prepend:${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/bin" )
            else()
                list( PREPEND dll_path_modification
                    "PATH=path_list_prepend:${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin" )
            endif()
        endif()

        set_property( TEST ${test_name} APPEND PROPERTY ENVIRONMENT_MODIFICATION ${dll_path_modification} )
    endforeach()
endfunction()


macro(setup_qa_env target_name)
    set( MACOS_BIN "" )
    if( APPLE AND ${target_name} STREQUAL "qa_cli" )
        # The bundle directory the CLI is built into (OSX_BUNDLE_BUILD_BIN_DIR, from ${KICAD_BUNDLE_NAME}.app).
        set( MACOS_BIN "PATH=path_list_prepend:${OSX_BUNDLE_BUILD_BIN_DIR}" )
    endif()

    set( VCPKG_BIN "" )
    if( MSVC )
        if( CMAKE_BUILD_TYPE STREQUAL "Debug" )
            set( VCPKG_BIN "PATH=path_list_prepend:${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/bin" )
        else()
            set( VCPKG_BIN "PATH=path_list_prepend:${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin" )
        endif()
    endif()

    # Once we move the cmake minimum to 3.22, we can use this for all platforms and not just MSVC
    # the old method only worked on MSVC due to a bug in cmake which was later fixed after ENVIRONMENT_MODIFICATION was added
    set( PATH_MODIFICATION
      "${VCPKG_BIN}"
      "${MACOS_BIN}"
      "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/kicad/"
      "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/common/"
      "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/api/"
      "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/common/gal/"
      "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/pcb/"
      "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/sch/"
      "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/fp/" )

    set_tests_properties( ${target_name}
        PROPERTIES
            ENVIRONMENT_MODIFICATION "${PATH_MODIFICATION}"
    )

    get_test_property( ${target_name} ENVIRONMENT current_env )

    # We now add another variable that holds the same paths as above but explicitly so that python tests
    # can configure python using its os.add_dll_directory() function. because python wont read from PATH anymore.
    set( KICAD_BUILD_PATHS
    "KICAD_BUILD_PATHS=${CMAKE_BINARY_DIR}/kicad:${CMAKE_BINARY_DIR}/common:${CMAKE_BINARY_DIR}/api:${CMAKE_BINARY_DIR}/common/gal:${CMAKE_BINARY_DIR}/pcb:${CMAKE_BINARY_DIR}/sch:${CMAKE_BINARY_DIR}/fp"
    )

    # We also set KICAD_RUN_FROM_BUILD_DIR as its the only way all unit tests will run from the build directory
    set( new_env "KICAD_RUN_FROM_BUILD_DIR=1;${current_env};${KICAD_BUILD_PATHS}" )
    set_tests_properties( ${target_name}
        PROPERTIES
            ENVIRONMENT "${new_env}"
    )
endmacro()

# The time limits of the tests that set their own (ui, qa_api, the mergetool end-to-end case, drc_proto), in seconds. A
# build that runs several times slower (a sanitizer build, valgrind) multiplies them: -DKICAD_QA_TIMEOUT_SCALE=<factor>.
# ctest's --timeout does not override a test's own TIMEOUT property.
set( KICAD_QA_TIMEOUT_SCALE 1 CACHE STRING "Factor applied to the QA tests' own time limits" )
foreach( _seconds 60 200 300 600 )
    math( EXPR KICAD_QA_TIMEOUT_${_seconds} "${_seconds} * ${KICAD_QA_TIMEOUT_SCALE}" )
endforeach()

# Shared QA helper libraries
add_subdirectory( qa_utils )
add_subdirectory( pcb_utils )
add_subdirectory( schematic_utils )

# Unit tests
add_subdirectory( tests )

# Utility/debugging/profiling programs
add_subdirectory( tools )
add_subdirectory( fuzz )

if( KICAD_SIGNAL_INTEGRITY )
    #add_subdirectory( ibis )
endif()

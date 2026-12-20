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

## Unit tests
add_subdirectory( api )
add_subdirectory( common )
add_subdirectory( diff_merge )
add_subdirectory( gbr )
add_subdirectory( sch )
add_subdirectory( libs )
add_subdirectory( pcb )
add_subdirectory( ui )

if( KICAD_SPICE_QA )
    add_subdirectory( spice )
endif()

# Guard: a suite must leave an empty home directory empty (see check_no_user_writes.cmake). Listing the tests runs the
# module's start-up, which loads the settings manager; qa_common also runs a real suite.
foreach( guarded_suite qa_common qa_sch qa_pcb qa_gbr qa_diff_merge qa_api qa_spice )
    if( TARGET ${guarded_suite} )
        set( guard_arguments --list_content )

        if( guarded_suite STREQUAL "qa_common" )
            set( guard_arguments --run_test=KictiumPaths )
        endif()

        add_test( NAME ${guarded_suite}_leaves_home_empty
            COMMAND ${CMAKE_COMMAND}
                -DQA_EXECUTABLE=$<TARGET_FILE:${guarded_suite}>
                "-DQA_ARGUMENTS=${guard_arguments}"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/check_no_user_writes.cmake
        )
        setup_qa_dll_path( ${guarded_suite}_leaves_home_empty )
    endif()
endforeach()

# Guard: no test may change the committed QA settings (qa/data/config).  The suites work on a temporary copy of it
# (KI_TEST::SetMockConfigDir), so a write to the tracked files means a path escaped that copy.  The snapshot runs before
# every test in the directories below and the comparison after the last of them (see check_qa_config_unchanged.cmake).
set( qa_config_snapshot "${CMAKE_CURRENT_BINARY_DIR}/qa_config_snapshot.txt" )

add_test( NAME qa_config_snapshot
    COMMAND ${CMAKE_COMMAND} -DMODE=snapshot -DCONFIG_DIR=${CMAKE_SOURCE_DIR}/qa/data/config
        -DSNAPSHOT_FILE=${qa_config_snapshot} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_qa_config_unchanged.cmake
)
add_test( NAME qa_config_unchanged
    COMMAND ${CMAKE_COMMAND} -DMODE=verify -DCONFIG_DIR=${CMAKE_SOURCE_DIR}/qa/data/config
        -DSNAPSHOT_FILE=${qa_config_snapshot} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_qa_config_unchanged.cmake
)
set_tests_properties( qa_config_snapshot PROPERTIES FIXTURES_SETUP qa_config_pristine )
set_tests_properties( qa_config_unchanged PROPERTIES FIXTURES_CLEANUP qa_config_pristine )

# Guard: no test may leave the QA data (qa/data) different from git's, an ignored file included, such as the lock a
# project loaded in place leaves (#914).  A fixture, like the one above, so the comparison runs after every test that
# requires it in any subset of tests and at any -j; a test that only depended on the others would run early or not at
# all when a subset is selected (see check_qa_data_untouched.cmake).
find_package( Git )
set( qa_data_snapshot "${CMAKE_CURRENT_BINARY_DIR}/qa_data_snapshot.txt" )

add_test( NAME qa_data_snapshot
    COMMAND ${CMAKE_COMMAND} -DMODE=snapshot -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DGIT=${GIT_EXECUTABLE}
        -DSNAPSHOT_FILE=${qa_data_snapshot} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_qa_data_untouched.cmake
)
add_test( NAME qa_data_untouched
    COMMAND ${CMAKE_COMMAND} -DMODE=verify -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DGIT=${GIT_EXECUTABLE}
        -DSNAPSHOT_FILE=${qa_data_snapshot} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_qa_data_untouched.cmake
)
set_tests_properties( qa_data_snapshot PROPERTIES FIXTURES_SETUP qa_data_untouched
                      SKIP_REGULAR_EXPRESSION "QA data check skipped:" )
set_tests_properties( qa_data_untouched PROPERTIES FIXTURES_CLEANUP qa_data_untouched
                      SKIP_REGULAR_EXPRESSION "QA data check skipped:" )

if( KICAD_TEST_XML_OUTPUT )
    # To do this, you will need xmlrunner
    set( PYTEST_ARGS_QAPYTHON --junitxml=${CMAKE_CURRENT_BINARY_DIR}/qapython.junit-results.xml )
    set( PYTEST_ARGS_QACLI --junitxml=${CMAKE_CURRENT_BINARY_DIR}/qacli.junit-results.xml )
endif()

set( EXTRA_PYTEST_ENVIRONMENT "" )

if( APPLE )
    # We need to use the installed kicad-cli not the build dir to run these tests
    get_filename_component( CAIRO_LIB_BASE "${CAIRO_LIBRARY}" DIRECTORY )
    set( EXTRA_PYTEST_ENVIRONMENT "DYLD_FALLBACK_LIBRARY_PATH=${CAIRO_LIB_BASE}" )

elseif ( MSVC )
    set( EXTRA_PYTEST_ENVIRONMENT "FONTCONFIG_PATH=${CMAKE_SOURCE_DIR}/qa/resources/windows/fonts/;PYTHONUTF8=1;PYTHONIOENCODING=utf-8" )
endif()

# Use pytest-xdist for parallel CLI test execution when available
execute_process(
    COMMAND ${PYTHON_EXECUTABLE} -c "import xdist"
    RESULT_VARIABLE PYTEST_XDIST_RESULT
    OUTPUT_QUIET
    ERROR_QUIET
)

if( PYTEST_XDIST_RESULT EQUAL 0 )
    set( PYTEST_PARALLEL_ARGS -n auto )
    message( STATUS "pytest-xdist found, qa_cli tests will run in parallel" )
else()
    set( PYTEST_PARALLEL_ARGS "" )
    message( STATUS "pytest-xdist not found, qa_cli tests will run sequentially" )
endif()

# qa_cli is pytest, and the interpreter it runs under must have it (qa/tests/requirements.txt). A bare interpreter, such as
# the one a package manager brings with its libraries, fails the test with "No module named pytest": say so when
# configuring, not when running.
execute_process(
    COMMAND ${PYTHON_EXECUTABLE} -c "import pytest"
    RESULT_VARIABLE PYTEST_RESULT
    OUTPUT_QUIET
    ERROR_QUIET
)

if( NOT PYTEST_RESULT EQUAL 0 )
    message( WARNING "qa_cli will fail: ${PYTHON_EXECUTABLE} has no pytest module. Install qa/tests/requirements.txt "
                     "into it, or configure with -DPYTHON_EXECUTABLE=<an interpreter that has them>." )
endif()

add_test(NAME qa_cli
    COMMAND ${PYTHON_EXECUTABLE} -m pytest ${PYTEST_PARALLEL_ARGS}
            ${CMAKE_CURRENT_SOURCE_DIR}/cli ${PYTEST_ARGS_QACLI}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
)

set_tests_properties( qa_cli
    PROPERTIES
        ENVIRONMENT "KICAD_CLI=$<TARGET_FILE:kicad-cli>;PYTHONPATH=${CMAKE_BINARY_DIR}/pcb;${PYTHON_QA_PATH};${EXTRA_PYTEST_ENVIRONMENT}"
)

setup_qa_env( qa_cli )

# Target to install python dependencies for QA via pip
add_custom_target( qa_python_deps
        COMMAND ${PYTHON_EXECUTABLE} -m ensurepip
        COMMAND ${PYTHON_EXECUTABLE} -m pip install -r ${CMAKE_CURRENT_SOURCE_DIR}/requirements.txt )
# Wrap every test of this directory tree in the guards' fixtures (qa_config_pristine and qa_data_untouched, defined
# above), so the snapshots run first and the comparisons last whichever subset of tests is selected.  Setting a property
# on a test of another directory needs CMake 3.28; with an older one only the tests of this directory are wrapped.
function( kicad_require_qa_guard_fixtures aDirectory )
    get_property( directory_tests DIRECTORY "${aDirectory}" PROPERTY TESTS )

    foreach( test_name ${directory_tests} )
        if( NOT test_name MATCHES "^qa_(config|data)_(snapshot|unchanged|untouched)$" )
            if( CMAKE_VERSION VERSION_GREATER_EQUAL 3.28 )
                set_property( TEST ${test_name} DIRECTORY "${aDirectory}" APPEND PROPERTY FIXTURES_REQUIRED
                              qa_config_pristine qa_data_untouched )
            elseif( aDirectory STREQUAL CMAKE_CURRENT_SOURCE_DIR )
                set_property( TEST ${test_name} APPEND PROPERTY FIXTURES_REQUIRED qa_config_pristine qa_data_untouched )
            endif()
        endif()
    endforeach()

    get_property( subdirectories DIRECTORY "${aDirectory}" PROPERTY SUBDIRECTORIES )

    foreach( subdirectory ${subdirectories} )
        kicad_require_qa_guard_fixtures( "${subdirectory}" )
    endforeach()
endfunction()

kicad_require_qa_guard_fixtures( "${CMAKE_CURRENT_SOURCE_DIR}" )

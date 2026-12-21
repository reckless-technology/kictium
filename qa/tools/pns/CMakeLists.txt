#
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright (C) 2017 CERN
# @author Alejandro García Montoro <alejandro.garciamontoro@gmail.com>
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


find_package(Boost COMPONENTS unit_test_framework REQUIRED)
find_package( wxWidgets 3.0.0 COMPONENTS gl aui adv html core net base xml stc REQUIRED )

add_compile_definitions( BOOST_TEST_DYN_LINK PCBNEW USE_TOOL_MANAGER)


set( COMMON_SRCS
    ../../../pcb/net_chain_bridging.cpp
    ../../../pcb/drc/drc_creepage_utils.cpp
    ../../../pcb/drc/drc_creepage_engine.cpp
    ../../../pcb/drc/drc_rule.cpp
    ../../../pcb/drc/drc_rule_condition.cpp
    ../../../pcb/drc/drc_rule_parser.cpp
    ../../../pcb/drc/drc_test_provider.cpp
    ../../../pcb/drc/drc_test_provider_creepage.cpp
    ../../../pcb/drc/drc_test_provider_copper_clearance.cpp
    ../../../pcb/drc/drc_test_provider_hole_to_hole.cpp
    ../../../pcb/drc/drc_test_provider_edge_clearance.cpp
    ../../../pcb/drc/drc_test_provider_hole_size.cpp
    ../../../pcb/drc/drc_test_provider_disallow.cpp
    ../../../pcb/drc/drc_test_provider_track_width.cpp
    ../../../pcb/drc/drc_test_provider_annular_width.cpp
    ../../../pcb/drc/drc_test_provider_connectivity.cpp
    ../../../pcb/drc/drc_test_provider_courtyard_clearance.cpp
    ../../../pcb/drc/drc_test_provider_via_diameter.cpp
    ../../../pcb/drc/drc_test_provider_schematic_parity.cpp
    ../../../pcb/drc/drc_test_provider_misc.cpp
    ../../../pcb/drc/drc_test_provider_solder_mask.cpp
    ../../../pcb/drc/drc_test_provider_silk_clearance.cpp
    ../../../pcb/drc/drc_test_provider_matched_length.cpp
    ../../../pcb/drc/drc_test_provider_diff_pair_coupling.cpp
    ../../../pcb/drc/drc_chain_topology.cpp
    ../../../pcb/drc/drc_engine.cpp
    ../../../pcb/drc/drc_item.cpp
    ../../../pcb/board_stackup_manager/stackup_predefined_prms.cpp
    mock_pcb_tuning_pattern.cpp    
    pns_log_file.cpp
    pns_log_player.cpp
    pns_test_debug_decorator.cpp
)

add_executable( pns_debug_tool
    ${COMMON_SRCS}
    pns_log_viewer_frame.cpp
    pns_log_viewer_frame_base.cpp
    label_manager.cpp
    ../../qa_utils/pcb_test_frame.cpp
    ../../qa_utils/pcb_test_selection_tool.cpp
    ../../qa_utils/test_app_main.cpp
    ../../qa_utils/utility_program.cpp
    ../../qa_utils/mocks.cpp

    playground.cpp
    pns_debug_tool_main.cpp
  )

# A GUI wxApp: without the manifest, wxWidgets stops it at startup on Windows
kicad_qa_tool_manifest( pns_debug_tool )

add_executable( qa_pns_regressions
  ${COMMON_SRCS}
  ../../qa_utils/pcb_test_frame.cpp
  ../../qa_utils/pcb_test_selection_tool.cpp
  ../../qa_utils/test_app_main.cpp
  ../../qa_utils/utility_program.cpp
  ../../qa_utils/mocks.cpp
  qa_pns_regressions_main.cpp
)


# The router's frame-time benchmark (pns_frame_benchmark.cpp explains how to run it). It is a tool, not a test:
# a large board takes minutes to load and replay, so it is not registered with ctest.
add_executable( pns_frame_benchmark
  ${COMMON_SRCS}
  ../../qa_utils/pcb_test_frame.cpp
  ../../qa_utils/pcb_test_selection_tool.cpp
  ../../qa_utils/test_app_main.cpp
  ../../qa_utils/utility_program.cpp
  ../../qa_utils/mocks.cpp
  pns_frame_benchmark.cpp
)

# Pcbnew tests, so pretend to be pcbnew (for units, etc)
target_compile_definitions( pns_debug_tool
    PRIVATE PCBNEW
)
target_compile_definitions( qa_pns_regressions
    PRIVATE PCBNEW TEST_APP_NO_MAIN
)
target_compile_definitions( pns_frame_benchmark
    PRIVATE PCBNEW TEST_APP_NO_MAIN
)
# Anytime we link to the kiface_objects, we have to add a dependency on the last object
# to ensure that the generated lexer files are finished being used before the qa runs in a
# multi-threaded build
add_dependencies( pns_debug_tool pcb )
add_dependencies( qa_pns_regressions pcb )
add_dependencies( pns_frame_benchmark pcb )


target_link_libraries( pns_debug_tool
    qa_pcb_utils
    connectivity
    pcbcommon
    pnsrouter
    gal
    common
    gal
    qa_utils
    dxflib_qcad
    tinyspline_lib
    nanosvg
    pcbcommon
    markdown_lib
    3d-viewer
    ${PCBNEW_IO_LIBRARIES}
    ${wxWidgets_LIBRARIES}
    ${GDI_PLUS_LIBRARIES}
    Boost::headers
    ${PCBNEW_EXTRA_LIBS}    # -lrt must follow Boost
)


target_link_libraries( qa_pns_regressions
    qa_pcb_utils
    connectivity
    pcbcommon
    pnsrouter
    gal
    common
    gal
    qa_utils
    dxflib_qcad
    tinyspline_lib
    nanosvg
    pcbcommon
    markdown_lib
    3d-viewer
    ${PCBNEW_IO_LIBRARIES}
    ${wxWidgets_LIBRARIES}
    ${GDI_PLUS_LIBRARIES}
    Boost::headers
    ${PCBNEW_EXTRA_LIBS}    # -lrt must follow Boost
)


include_directories( BEFORE ${INC_BEFORE} )
include_directories(
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/3d-viewer
    ${CMAKE_SOURCE_DIR}/common
    ${CMAKE_SOURCE_DIR}/pcb
    ${CMAKE_SOURCE_DIR}/pcb/router
    ${CMAKE_SOURCE_DIR}/pcb/tools
    ${CMAKE_SOURCE_DIR}/pcb/dialogs
    ${CMAKE_SOURCE_DIR}/polygon
    ${CMAKE_SOURCE_DIR}/common/geometry
    ${CMAKE_SOURCE_DIR}/qa/common
    ${CMAKE_SOURCE_DIR}/qa/qa_utils
    ${CMAKE_SOURCE_DIR}/qa/qa_utils/include
    ${INC_AFTER}
)

kicad_add_boost_test( qa_pns_regressions qa_pns_regressions )

# The QA guards wrap only the tests under qa/tests (kicad_require_qa_guard_fixtures), and this one loads its cases'
# projects in place from the PCB test data, so it names both fixtures itself (#916). Fixture names are global, and a
# test's own directory sets them on any CMake version.
set_property( TEST qa_pns_regressions APPEND PROPERTY FIXTURES_REQUIRED qa_config_pristine qa_data_untouched )

setup_qa_dll_path( qa_pns_regressions )

target_link_libraries( pns_frame_benchmark
    qa_pcb_utils
    connectivity
    pcbcommon
    pnsrouter
    gal
    common
    gal
    qa_utils
    dxflib_qcad
    tinyspline_lib
    nanosvg
    pcbcommon
    markdown_lib
    3d-viewer
    ${PCBNEW_IO_LIBRARIES}
    ${wxWidgets_LIBRARIES}
    ${GDI_PLUS_LIBRARIES}
    Boost::headers
    ${PCBNEW_EXTRA_LIBS}    # -lrt must follow Boost
)

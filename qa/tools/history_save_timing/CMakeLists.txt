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

add_executable( qa_history_save_timing
    history_save_timing.cpp

    # Global mock objects pulled in by pcb_kiface_objects
    ${CMAKE_SOURCE_DIR}/qa/mocks/kicad/common_mocks.cpp
)

# Build against the same pcbnew definitions the kiface uses (units, etc).
target_compile_definitions( qa_history_save_timing PRIVATE PCBNEW )

# Linking the kiface objects pulls in generated lexer sources; depend on the
# pcbnew kiface so those are finished before a multi-threaded build links us.
add_dependencies( qa_history_save_timing pcb )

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
    ${CMAKE_SOURCE_DIR}/qa/qa_utils
    ${CMAKE_SOURCE_DIR}/qa/mocks/include
    ${INC_AFTER}
)

# The qa_pcb link set, without Boost's unit test framework: the tool owns its main().
target_link_libraries( qa_history_save_timing
    qa_pcb_utils
    pcb_kiface_objects
    3d-viewer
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
    markdown_lib
    nlohmann_json
    ${PCBNEW_IO_LIBRARIES}
    ${wxWidgets_LIBRARIES}
    ${GDI_PLUS_LIBRARIES}
    Boost::headers
    ${PCBNEW_EXTRA_LIBS}    # -lrt must follow Boost
)

if( NOT KICAD_BUILD_QA_TESTS )
    set_target_properties( qa_history_save_timing PROPERTIES EXCLUDE_FROM_ALL TRUE )
endif()

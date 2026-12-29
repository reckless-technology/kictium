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

# The UI smoke suite: each case starts a real editor from the build tree in a private Xvfb display, drives it with
# xdotool and compares screenshots (see README.md). Linux only. A case exits with 77, which ctest reports as skipped,
# when Xvfb, xdotool or ImageMagick is missing, so a machine without them still passes `ctest`.
#
#   ctest -L ui                                       run the suite
#   KICAD_UI_UPDATE_REFERENCES=1 ctest -L ui          rewrite the reference pictures

if( NOT UNIX OR APPLE )
    return()
endif()

if( NOT PYTHON_EXECUTABLE )
    find_program( PYTHON_EXECUTABLE NAMES python3 python )
endif()

if( NOT PYTHON_EXECUTABLE )
    message( STATUS "No Python interpreter found: the UI smoke suite (ctest -L ui) is not registered" )
    return()
endif()

# A case is a script and its arguments; its name is the test's name.
function( kicad_add_ui_test aName aScript )
    add_test( NAME ${aName}
              COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/${aScript}
                      --build-dir ${CMAKE_BINARY_DIR} --source-dir ${CMAKE_SOURCE_DIR}
                      --output-dir ${CMAKE_CURRENT_BINARY_DIR}/output ${ARGN} )

    set_tests_properties( ${aName} PROPERTIES
        LABELS ui
        TIMEOUT ${KICAD_QA_TIMEOUT_300}
        SKIP_RETURN_CODE 77 )
    # No RESOURCE_LOCK (it serialized the whole suite until #590): a case holds nothing another case holds. Its own
    # Xvfb, its own home, configuration, cache and temporary directories, and a private copy of its demo project
    # (qa/tests/ui/README.md, "Running in parallel"), so `ctest -j N` runs N cases side by side.
endfunction()

kicad_add_ui_test( ui_startup_pcb           case_startup.py --editor pcb )
kicad_add_ui_test( ui_startup_sch         case_startup.py --editor sch )
kicad_add_ui_test( ui_no_images_sch        case_no_images.py --editor sch )
kicad_add_ui_test( ui_no_images_pcb          case_no_images.py --editor pcb )
kicad_add_ui_test( ui_key_sequence_route       case_key_sequence.py )
kicad_add_ui_test( ui_key_sequence_delay       case_key_sequence_delay.py )
foreach( scenario two star wheel_route wheel_idle )
    kicad_add_ui_test( ui_route_via_keys_${scenario} case_route_via_keys.py --scenario ${scenario} )
endforeach()
foreach( scenario line gauge gloss accordion )
    kicad_add_ui_test( ui_route_heads_up_${scenario} case_route_heads_up.py --scenario ${scenario} )
endforeach()
foreach( scenario subnet pair miter )
    kicad_add_ui_test( ui_route_keys_two_${scenario} case_route_keys_two.py --scenario ${scenario} )
endforeach()
kicad_add_ui_test( ui_route_drag_heads_up     case_route_drag_heads_up.py )
kicad_add_ui_test( ui_route_clearance_key     case_route_clearance_key.py )
foreach( scenario undo_picking undo_spreading fill shift_click )
    kicad_add_ui_test( ui_route_spread_tracks_${scenario} case_spread_tracks.py --scenario ${scenario} )
endforeach()
kicad_add_ui_test( ui_route_via_type          case_route_via_type.py )
kicad_add_ui_test( ui_route_inline_drag_mode  case_route_inline_drag_mode.py )
foreach( scenario shove walkaround highlight loop_shove loop_walkaround loop_highlight via_placed via_on_cursor pair
                  tool untouched )
    kicad_add_ui_test( ui_route_escape_${scenario} case_route_escape.py --scenario ${scenario} )
endforeach()
foreach( scenario selected unselected move box changed )
    kicad_add_ui_test( ui_route_center_break_${scenario} case_route_center_break.py --scenario ${scenario} )
endforeach()
kicad_add_ui_test( ui_positional_reannotate    case_positional_reannotate.py )
kicad_add_ui_test( ui_rules_editor             case_rules_editor.py )
# the rules editor case opens the editor twice and drives forty steps, one more than a case of one dialog does
set_tests_properties( ui_rules_editor PROPERTIES TIMEOUT ${KICAD_QA_TIMEOUT_600} )
kicad_add_ui_test( ui_rules_settings           case_rules_settings.py )
# six links, each opened, clicked and compared with the node selected by hand: twelve openings of the editor
kicad_add_ui_test( ui_rules_links              case_rules_links.py )
set_tests_properties( ui_rules_links PROPERTIES TIMEOUT ${KICAD_QA_TIMEOUT_600} )
kicad_add_ui_test( ui_load_drawing             case_load_drawing.py )
# the case copies and opens the Jetson baseboard demo, an 85 MB board
set_tests_properties( ui_load_drawing PROPERTIES TIMEOUT ${KICAD_QA_TIMEOUT_600} )
kicad_add_ui_test( ui_rules_priorities         case_rules_priorities.py )
kicad_add_ui_test( ui_layer_stack_manager      case_layer_stack_manager.py )
kicad_add_ui_test( ui_stackup_stale            case_stackup_stale.py )
kicad_add_ui_test( ui_stackup_grid_keys        case_stackup_grid_keys.py )
kicad_add_ui_test( ui_tab_returns_for_command  case_tab_returns_for_command.py )
kicad_add_ui_test( ui_rule_wizard              case_rule_wizard.py )
kicad_add_ui_test( ui_clearance_matrix         case_clearance_matrix.py )
kicad_add_ui_test( ui_query_helper             case_query_helper.py )
kicad_add_ui_test( ui_annotate_schematic       case_annotate_schematic.py )
kicad_add_ui_test( ui_altium_export            case_altium_export.py )
kicad_add_ui_test( ui_3d_viewer_keys           case_3d_viewer.py )
kicad_add_ui_test( ui_layer_tab_bar            case_layer_tab_bar.py )
kicad_add_ui_test( ui_heads_up_display         case_heads_up_display.py )
foreach( scenario normal mask dim )
    kicad_add_ui_test( ui_heads_up_over_selection_${scenario} case_heads_up_over_selection.py --scenario ${scenario} )
endforeach()
kicad_add_ui_test( ui_measure_distance          case_measure_distance.py )
kicad_add_ui_test( ui_measure_primitives        case_measure_primitives.py )
kicad_add_ui_test( ui_measure_selected          case_measure_selected.py )
kicad_add_ui_test( ui_board_report              case_board_report.py )
kicad_add_ui_test( ui_reports_menu              case_reports_menu.py )
kicad_add_ui_test( ui_units_toggle              case_units_toggle.py )
kicad_add_ui_test( ui_messages_panel           case_messages_panel.py )
kicad_add_ui_test( ui_polygon_pour_placement   case_polygon_pour_placement.py )
kicad_add_ui_test( ui_polygon_pour_move        case_polygon_pour_move.py )
kicad_add_ui_test( ui_polygon_pour_tab_pause   case_polygon_pour_tab_pause.py )
kicad_add_ui_test( ui_polygon_pour_close_paused case_polygon_pour_close_paused.py )
kicad_add_ui_test( ui_polygon_pour_reset_paused case_polygon_pour_reset_paused.py )
kicad_add_ui_test( ui_polygon_pour_escape      case_polygon_pour_escape.py )
kicad_add_ui_test( ui_polygon_pour_keys        case_polygon_pour_keys.py )
# the shape loop of the drawing tool leaves no snap guides after a line or a reference image is finished or
# abandoned (#792, #796)
foreach( how finish abandon )
    kicad_add_ui_test( ui_drawing_snap_guides_line_${how} case_drawing_snap_guides.py --tool line --how ${how} )
    kicad_add_ui_test( ui_drawing_snap_guides_image_${how} case_drawing_snap_guides.py --tool image --how ${how} )
    kicad_add_ui_test( ui_drawing_snap_guides_text_${how} case_drawing_snap_guides.py --tool text --how ${how} )
endforeach()
kicad_add_ui_test( ui_polygon_pour_fill_fields case_polygon_pour_fill_fields.py )
kicad_add_ui_test( ui_polygon_pours_menu       case_polygon_pours_menu.py )
kicad_add_ui_test( ui_polygon_manager          case_polygon_manager.py )
kicad_add_ui_test( ui_ratsnest_full_repaint    case_ratsnest_full_repaint.py )
kicad_add_ui_test( ui_pour_rules               case_pour_rules.py )
kicad_add_ui_test( ui_pour_order_animation     case_pour_order_animation.py )
kicad_add_ui_test( ui_pour_fill_page           case_pour_fill_page.py )
foreach( scenario off modified dependent auto )
    kicad_add_ui_test( ui_pour_refill_after_edit_${scenario} case_pour_refill_after_edit.py --scenario ${scenario} )
endforeach()
# the menu case opens the popup six times and places, shelves, restores and repours a pour
set_tests_properties( ui_polygon_pours_menu PROPERTIES TIMEOUT ${KICAD_QA_TIMEOUT_600} )
kicad_add_ui_test( ui_drc_overlay              case_drc_overlay.py )
kicad_add_ui_test( ui_violation_hover          case_violation_hover.py )
kicad_add_ui_test( ui_exclude_violation        case_exclude_violation.py )
kicad_add_ui_test( ui_drc_run_exclusions       case_drc_run_exclusions.py )
kicad_add_ui_test( ui_online_drc               case_online_drc.py )
kicad_add_ui_test( ui_online_drc_whole_board   case_online_drc.py --scenario whole_board )
kicad_add_ui_test( ui_online_drc_drop_undo     case_online_drc.py --scenario drop_undo )
kicad_add_ui_test( ui_history_save             case_history_save.py )
kicad_add_ui_test( ui_history_save_retry       case_history_save.py --scenario retry )
kicad_add_ui_test( ui_history_save_route       case_history_save.py --scenario route )

# These six assert how long the pointer waits: beside other cases the limit measures the neighbors (#608). RUN_SERIAL
# has ctest run each one alone; the rest of the suite stays parallel. Another job on the machine is not seen by it, so
# the limits also take off the time the editor's threads spent waiting for a processor (#697, README.md).
set_tests_properties( ui_online_drc ui_online_drc_whole_board ui_online_drc_drop_undo
                      ui_history_save ui_history_save_retry ui_history_save_route
                      PROPERTIES RUN_SERIAL TRUE )
kicad_add_ui_test( ui_drc_dialog               case_drc_dialog.py )
kicad_add_ui_test( ui_browse_violations        case_browse_violations.py )
kicad_add_ui_test( ui_panel_keys              case_panel_keys.py )
kicad_add_ui_test( ui_document_properties_pcb    case_document_properties_pcb.py )
kicad_add_ui_test( ui_document_properties_sch  case_document_properties_sch.py )
kicad_add_ui_test( ui_panel_focus             case_panel_focus.py )
kicad_add_ui_test( ui_schematic_wire_menu      case_wire_menu.py )
kicad_add_ui_test( ui_schematic_nudge          case_nudge.py )
kicad_add_ui_test( ui_nudge_keys_sch     case_nudge_keys.py --editor sch )
kicad_add_ui_test( ui_nudge_keys_pcb        case_nudge_keys.py --editor pcb )
kicad_add_ui_test( ui_find_similar_pcb     case_find_similar_pcb.py )
kicad_add_ui_test( ui_find_similar_sch   case_find_similar_sch.py )
kicad_add_ui_test( ui_multi_edit              case_multi_edit.py )
kicad_add_ui_test( ui_properties_width_undo   case_properties_width_undo.py )
kicad_add_ui_test( ui_find_similar_modes      case_find_similar_modes.py )
kicad_add_ui_test( ui_selection_memory_pcb  case_selection_memory_pcb.py )
kicad_add_ui_test( ui_selection_memory_sch case_selection_memory_sch.py )
kicad_add_ui_test( ui_in_place_editing         case_in_place_editing.py )
kicad_add_ui_test( ui_in_place_symbol_value    case_in_place_symbol_value.py --value visible )
kicad_add_ui_test( ui_in_place_symbol_hidden   case_in_place_symbol_value.py --value hidden )
kicad_add_ui_test( ui_2d_presets               case_2d_presets.py )
kicad_add_ui_test( ui_multi_layer_preset      case_multi_layer.py --theme preset )
kicad_add_ui_test( ui_multi_layer_stock       case_multi_layer.py --theme stock )
kicad_add_ui_test( ui_stack_draw_order         case_stack_draw_order.py )
kicad_add_ui_test( ui_layer_tab_menu           case_layer_tab_menu.py )
kicad_add_ui_test( ui_layer_tab_names          case_layer_tab_names.py )
kicad_add_ui_test( ui_layer_highlight          case_layer_highlight.py )
kicad_add_ui_test( ui_layer_drawing_order      case_layer_drawing_order.py )
# the case opens Preferences four times and redraws the board in six states
set_tests_properties( ui_layer_drawing_order PROPERTIES TIMEOUT ${KICAD_QA_TIMEOUT_600} )
kicad_add_ui_test( ui_move_component           case_move_component.py )
kicad_add_ui_test( ui_move_placement           case_move_placement.py )
kicad_add_ui_test( ui_jump                     case_jump.py )
kicad_add_ui_test( ui_move_modes               case_move_modes.py )
kicad_add_ui_test( ui_move_reroute            case_move_reroute.py )
kicad_add_ui_test( ui_move_reroute_drag       case_move_reroute_drag.py )
kicad_add_ui_test( ui_move_reroute_turned     case_move_reroute_turned.py )
kicad_add_ui_test( ui_kictium_isolation      case_kictium_isolation.py )
kicad_add_ui_test( ui_change_order_forward     case_change_order_forward.py )
kicad_add_ui_test( ui_change_order_back        case_change_order_back.py )
kicad_add_ui_test( ui_click_selection         case_click_selection.py )
kicad_add_ui_test( ui_align_keys               case_align_keys.py )
kicad_add_ui_test( ui_full_screen_pcb      case_full_screen.py --editor pcb )
kicad_add_ui_test( ui_full_screen_sch    case_full_screen.py --editor sch )
kicad_add_ui_test( ui_back_overlay             case_back_overlay.py )
kicad_add_ui_test( ui_net_color_override      case_net_color_override.py )
kicad_add_ui_test( ui_board_insight_hover      case_board_insight_hover.py )
kicad_add_ui_test( ui_panel_function_keys     case_panel_function_keys.py )
kicad_add_ui_test( ui_panel_chord_keys        case_panel_chord_keys.py )
kicad_add_ui_test( ui_tab_strip_keys          case_tab_strip_keys.py )
kicad_add_ui_test( ui_property_grid_chords    case_property_grid_chords.py )
kicad_add_ui_test( ui_document_tabs           case_document_tabs.py )
kicad_add_ui_test( ui_appearance_ctrl_tab     case_appearance_ctrl_tab.py )
kicad_add_ui_test( ui_preset_switcher_key      case_preset_switcher_key.py )
kicad_add_ui_test( ui_sheet_tabs              case_sheet_tabs.py )
kicad_add_ui_test( ui_sheet_root_close        case_sheet_root_close.py )
kicad_add_ui_test( ui_docked_3d               case_docked_3d.py )
kicad_add_ui_test( ui_docked_3d_keys          case_docked_3d_keys.py )
kicad_add_ui_test( ui_docked_3d_state         case_docked_3d_state.py )
kicad_add_ui_test( ui_board_shape              case_board_shape.py )
kicad_add_ui_test( ui_board_planning           case_board_planning.py )
kicad_add_ui_test( ui_board_planning_shape     case_board_planning_shape.py )
kicad_add_ui_test( ui_origin                   case_origin.py )
kicad_add_ui_test( ui_grid_list                case_grid.py )
kicad_add_ui_test( ui_snap_grid                case_snap_grid.py )
kicad_add_ui_test( ui_cartesian_grid_editor   case_cartesian_grid_editor.py )
kicad_add_ui_test( ui_select_menus             case_select_menus.py )
kicad_add_ui_test( ui_footprint_editor_menus    case_footprint_editor_menus.py )
kicad_add_ui_test( ui_gerber_viewer_menus       case_gerber_viewer_menus.py )
kicad_add_ui_test( ui_simulator_menus           case_simulator_menus.py )
kicad_add_ui_test( ui_project_manager_menus     case_project_manager_menus.py )
kicad_add_ui_test( ui_slot_keys_editor          case_slot_keys_editor.py )
kicad_add_ui_test( ui_slot_keys_manager         case_slot_keys_manager.py )
kicad_add_ui_test( ui_symbol_editor_menus       case_symbol_editor_menus.py )
kicad_add_ui_test( ui_menu_first_opening        case_menu_first_opening.py )
kicad_add_ui_test( ui_sch_library_panel         case_sch_library_panel.py )
kicad_add_ui_test( ui_symbol_models_panel       case_symbol_models_panel.py )
kicad_add_ui_test( ui_symbol_models_footprint   case_symbol_models_footprint.py )
kicad_add_ui_test( ui_model_manager             case_model_manager.py )
kicad_add_ui_test( ui_library_options           case_library_options.py )
kicad_add_ui_test( ui_symbol_modes              case_symbol_modes.py )
kicad_add_ui_test( ui_symbol_wizard             case_symbol_wizard.py )
kicad_add_ui_test( ui_zoom_readout_after_resize case_zoom_readout_after_resize.py )
kicad_add_ui_test( ui_update_from_pcb_libraries case_update_from_pcb_libraries.py )
kicad_add_ui_test( ui_destination_library      case_destination_library.py )
kicad_add_ui_test( ui_footprint_editor_panel    case_footprint_editor_panel.py )
kicad_add_ui_test( ui_check_box_keys            case_check_box_keys.py )
kicad_add_ui_test( ui_pcb_library_mask_choice   case_pcb_library_mask_choice.py )
kicad_add_ui_test( ui_footprint_editor_focus_keys case_footprint_editor_focus_keys.py )
kicad_add_ui_test( ui_symbol_editor_focus_keys  case_symbol_editor_focus_keys.py )
kicad_add_ui_test( ui_symbol_tab_keys           case_symbol_tab_keys.py )
kicad_add_ui_test( ui_footprint_tab_keys        case_footprint_tab_keys.py )
kicad_add_ui_test( ui_menu_close_focus          case_menu_close_focus.py )
kicad_add_ui_test( ui_properties_tab            case_properties_tab.py )
kicad_add_ui_test( ui_properties_shift_tab_viewports case_properties_shift_tab_viewports.py )
kicad_add_ui_test( ui_properties_invalid_length case_properties_invalid_length.py )
kicad_add_ui_test( ui_pour_invalid_area         case_pour_invalid_area.py )
kicad_add_ui_test( ui_appearance_focus_keys     case_appearance_focus_keys.py )
kicad_add_ui_test( ui_library_tree_arrows       case_library_tree_arrows.py )
kicad_add_ui_test( ui_ipc_footprint_wizard      case_ipc_footprint_wizard.py )
kicad_add_ui_test( ui_cross_probe             case_cross_probe.py )
kicad_add_ui_test( ui_cross_select            case_cross_select.py )
# both editors in one process and about sixty waits for the whole screen to settle: 119 s on a quiet machine, up to
# 245 s on a runner with eight cases at once, which left the 300 s limit no margin (#765)
set_tests_properties( ui_cross_select PROPERTIES TIMEOUT ${KICAD_QA_TIMEOUT_600} )
kicad_add_ui_test( ui_cross_select_dimming case_cross_select_options.py --option dimming )
kicad_add_ui_test( ui_cross_select_zooming case_cross_select_options.py --option zooming )
kicad_add_ui_test( ui_cross_select_reposition case_cross_select_options.py --option reposition )
kicad_add_ui_test( ui_cross_select_focus case_cross_select_options.py --option focus )
kicad_add_ui_test( ui_cross_select_nets case_cross_select_options.py --option nets )
kicad_add_ui_test( ui_cross_select_pins case_cross_select_options.py --option pins )
kicad_add_ui_test( ui_navigation_preferences case_navigation_preferences.py )
kicad_add_ui_test( ui_undo_granularity        case_undo_granularity.py )
foreach( scenario shift always off )
    kicad_add_ui_test( ui_live_net_highlight_${scenario} case_live_net_highlight.py --scenario ${scenario} )
endforeach()
kicad_add_ui_test( ui_board_insight_hover_first_motion case_board_insight_hover_first_motion.py )

# Checks of the suite's own code, which start no editor: a case imports only ui_common and the harness (#856), the
# harness's relative luminance equals sRGB's for every 8-bit color, and the harness fails a case whose editor reported
# its kept history text differing from the board (#897)
add_test( NAME ui_case_imports COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_case_imports.py )
add_test( NAME ui_history_text_scan
          COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_history_text_scan.py )
add_test( NAME ui_relative_luminance
          COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_relative_luminance.py )
set_tests_properties( ui_case_imports ui_history_text_scan ui_relative_luminance PROPERTIES LABELS ui )

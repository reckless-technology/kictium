/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#ifndef ALTIUM_PCB_LOSSES_H
#define ALTIUM_PCB_LOSSES_H

#include <wx/string.h>

/**
 * What the PCB Altium writers cannot write, each counted under its kind in the export report (#820). The text of each
 * kind is the sentence the user reads in the report, kept in one place, AltiumPcbLossText().
 */
enum class ALTIUM_PCB_LOSS
{
    CUSTOM_PAD_OUTLINE_WITHOUT_NEAREST_VERTEX,
    VIA_ON_UNMAPPED_LAYER,
    MICROVIA_AS_BLIND_VIA,
    RULE_AREA_ON_NO_COPPER_LAYER,
    RULE_AREA_KEEPING_FOOTPRINTS_OUT,
    RULE_AREA_WITHOUT_ALTIUM_RESTRICTION,
    PAD_ON_NO_COPPER_LAYER,
    PAD_OUTLINE_AS_REGION,
    THROUGH_HOLE_CUSTOM_PAD_ON_ONE_OUTER_LAYER,
    RECTANGULAR_HOLE_AS_SQUARE,
    GRAPHIC_ON_UNMAPPED_LAYER,
    DASHED_LINE_AS_SOLID,
    GRAPHIC_SHAPE_UNSUPPORTED,
    FILLED_GRAPHIC_OUTLINE_MERGED,
    TEXT_WIDTH_FACTOR_OUT_OF_RANGE,
    MULTILINE_TEXT_EQUAL_WIDTH_AND_HEIGHT,
    HIDDEN_TEXT,
    TEXT_ON_UNMAPPED_LAYER,
    GRAPHIC_ITEM_UNSUPPORTED,
    TRUETYPE_TEXT_EQUAL_WIDTH_AND_HEIGHT,
    TRUETYPE_FONT_NOT_INSTALLED,
    STROKE_TEXT_KNOCKOUT,
    TEXTBOX_BORDER_AS_LINES,
    TEXTBOX_MARGINS_DIFFER,
    TEXTBOX_KNOCKOUT,
    TEXT_VARIABLE_NOT_SUBSTITUTED,
    TEXT_VARIABLE_NEEDS_PARAMETER,
    TEXT_TAKEN_AS_SPECIAL_STRING,
    HIDDEN_REFERENCE_OR_VALUE,
    FOOTPRINT_ZONE,
    TRACK_ON_UNMAPPED_LAYER,
    DIMENSION_ON_UNMAPPED_LAYER,
    ORTHOGONAL_OR_LEADER_DIMENSION,
    BOARD_GRAPHIC_ITEM_UNSUPPORTED,
    ZONE_ON_NO_COPPER_LAYER,
    TEARDROP_ZONE,
    ZONE_RELIEF_ONLY_FOR_THROUGH_HOLE_PADS,
    ZONE_CORNERS_AND_ISLAND_REMOVAL,
    HATCH_ORIENTATION_UNSUPPORTED,
    POLYGON_BEYOND_FILE_LIMIT,
    MODEL_SCALE_NOT_ONE,
    HIDDEN_MODEL,
    EXTRUDED_BODY_WITHOUT_OUTLINE,
    EXTRUDED_BODY_PLACEMENT,
    EXTRUDED_BODY_MATERIAL,
    EMBEDDED_MODEL_FILE_MISSING,
    NET_BEYOND_FILE_LIMIT,
    FOOTPRINT_BEYOND_FILE_LIMIT,
    FOOTPRINT_NOT_IN_SCHEMATIC,
    ZONE_PRIORITIES,
    GROUP,
    BOARD_OUTLINE_BEYOND_FIRST,
    NET_CLASS_NAME_WITH_APOSTROPHE,
    NET_CLASS_DIFFERENTIAL_PAIR_SIZES,
    BOARD_MINIMUM_CLEARANCE_DIFFERS,
    COPPER_NEAR_UNPLATED_HOLE,
    SOLDER_PASTE_MARGIN_RATIO,
    ZONE_PAD_CONNECTION_DIFFERS,
    ZONE_CLEARANCE_DIFFERS,
    ZONE_WITHOUT_OWN_CLEARANCE,
    BOARD_SHAPE_GENERATED,
    MODEL_STEP_FILE_NOT_FOUND,
    LAYER_PAIR_NOT_DECLARED,
    CUSTOM_RULES_UNREADABLE,
    CUSTOM_RULE_CONSTRAINT,
    CUSTOM_RULE_CONDITION,
    CUSTOM_RULE_ON_LAYERS,
    CUSTOM_RULE_IGNORED,
    CUSTOM_RULE_VALUE,
    CUSTOM_RULE_REJECTED,
    COUNT ///< not a kind: the number of kinds
};


/// The report's sentence for \a aKind; empty for COUNT
inline wxString AltiumPcbLossText( ALTIUM_PCB_LOSS aKind )
{
    switch( aKind )
    {
    case ALTIUM_PCB_LOSS::CUSTOM_PAD_OUTLINE_WITHOUT_NEAREST_VERTEX:
        return wxS( "custom pad outline no vertex of which is nearest to the pad" );
    case ALTIUM_PCB_LOSS::VIA_ON_UNMAPPED_LAYER: return wxS( "via on a layer with no Altium counterpart" );
    case ALTIUM_PCB_LOSS::MICROVIA_AS_BLIND_VIA: return wxS( "microvia written as a blind via" );
    case ALTIUM_PCB_LOSS::RULE_AREA_ON_NO_COPPER_LAYER: return wxS( "rule area on no copper layer" );
    case ALTIUM_PCB_LOSS::RULE_AREA_KEEPING_FOOTPRINTS_OUT: return wxS( "rule area that keeps footprints out" );
    case ALTIUM_PCB_LOSS::RULE_AREA_WITHOUT_ALTIUM_RESTRICTION:
        return wxS( "rule area with no restriction Altium holds" );
    case ALTIUM_PCB_LOSS::PAD_ON_NO_COPPER_LAYER: return wxS( "pad on no copper layer" );
    case ALTIUM_PCB_LOSS::PAD_OUTLINE_AS_REGION: return wxS( "pad outline written as a region" );
    case ALTIUM_PCB_LOSS::THROUGH_HOLE_CUSTOM_PAD_ON_ONE_OUTER_LAYER:
        return wxS( "through-hole custom pad outline written on one outer layer" );
    case ALTIUM_PCB_LOSS::RECTANGULAR_HOLE_AS_SQUARE: return wxS( "rectangular hole written square" );
    case ALTIUM_PCB_LOSS::GRAPHIC_ON_UNMAPPED_LAYER: return wxS( "graphic on a layer with no Altium counterpart" );
    case ALTIUM_PCB_LOSS::DASHED_LINE_AS_SOLID: return wxS( "dashed line written solid" );
    case ALTIUM_PCB_LOSS::GRAPHIC_SHAPE_UNSUPPORTED: return wxS( "graphic shape Altium cannot hold" );
    case ALTIUM_PCB_LOSS::FILLED_GRAPHIC_OUTLINE_MERGED:
        return wxS( "outline of a filled graphic merged into its fill" );
    case ALTIUM_PCB_LOSS::TEXT_WIDTH_FACTOR_OUT_OF_RANGE: return wxS( "text width factor outside Altium's range" );
    case ALTIUM_PCB_LOSS::MULTILINE_TEXT_EQUAL_WIDTH_AND_HEIGHT:
        return wxS( "text in a frame drawn with equal width and height" );
    case ALTIUM_PCB_LOSS::HIDDEN_TEXT: return wxS( "hidden text" );
    case ALTIUM_PCB_LOSS::TEXT_ON_UNMAPPED_LAYER: return wxS( "text on a layer with no Altium counterpart" );
    case ALTIUM_PCB_LOSS::GRAPHIC_ITEM_UNSUPPORTED: return wxS( "graphic item Altium cannot hold" );
    case ALTIUM_PCB_LOSS::STROKE_TEXT_KNOCKOUT:
        return wxS( "knockout of a text in a stroke font (Altium knocks out TrueType only)" );
    case ALTIUM_PCB_LOSS::TRUETYPE_TEXT_EQUAL_WIDTH_AND_HEIGHT:
        return wxS( "TrueType text drawn with equal width and height" );
    case ALTIUM_PCB_LOSS::TRUETYPE_FONT_NOT_INSTALLED:
        return wxS( "TrueType text in a font which is not installed (its size is assumed)" );
    case ALTIUM_PCB_LOSS::TEXTBOX_BORDER_AS_LINES:
        return wxS( "text box border written as lines beside the text frame" );
    case ALTIUM_PCB_LOSS::TEXTBOX_MARGINS_DIFFER:
        return wxS( "text box with margins that differ (the largest is written)" );
    case ALTIUM_PCB_LOSS::TEXT_VARIABLE_NOT_SUBSTITUTED:
        return wxS( "text variable Altium has no special string for (shown as written)" );
    case ALTIUM_PCB_LOSS::TEXT_VARIABLE_NEEDS_PARAMETER:
        return wxS( "text variable Altium fills in only if its project has a parameter of that name" );
    case ALTIUM_PCB_LOSS::TEXT_TAKEN_AS_SPECIAL_STRING:
        return wxS( "literal text that Altium reads as one of its special strings" );
    case ALTIUM_PCB_LOSS::TEXTBOX_KNOCKOUT: return wxS( "knockout text box written without knockout" );
    case ALTIUM_PCB_LOSS::HIDDEN_REFERENCE_OR_VALUE: return wxS( "hidden reference or value" );
    case ALTIUM_PCB_LOSS::FOOTPRINT_ZONE: return wxS( "copper or other zone" );
    case ALTIUM_PCB_LOSS::TRACK_ON_UNMAPPED_LAYER: return wxS( "track on a layer with no Altium counterpart" );
    case ALTIUM_PCB_LOSS::DIMENSION_ON_UNMAPPED_LAYER: return wxS( "dimension on a layer with no Altium counterpart" );
    case ALTIUM_PCB_LOSS::ORTHOGONAL_OR_LEADER_DIMENSION:
        return wxS( "orthogonal or leader dimension (the reader has no counterpart for either)" );
    case ALTIUM_PCB_LOSS::BOARD_GRAPHIC_ITEM_UNSUPPORTED:
        return wxS( "board graphic item Altium cannot hold (table or other)" );
    case ALTIUM_PCB_LOSS::ZONE_ON_NO_COPPER_LAYER: return wxS( "zone on no copper layer" );
    case ALTIUM_PCB_LOSS::TEARDROP_ZONE: return wxS( "teardrop zone" );
    case ALTIUM_PCB_LOSS::ZONE_RELIEF_ONLY_FOR_THROUGH_HOLE_PADS:
        return wxS( "zone that connects through-hole pads only with relief" );
    case ALTIUM_PCB_LOSS::ZONE_CORNERS_AND_ISLAND_REMOVAL:
        return wxS( "zone corner style and removal of islands by area (polygons keep none of them)" );
    case ALTIUM_PCB_LOSS::HATCH_ORIENTATION_UNSUPPORTED: return wxS( "hatch orientation other than 0 or 45 degrees" );
    case ALTIUM_PCB_LOSS::POLYGON_BEYOND_FILE_LIMIT: return wxS( "polygon beyond the 65534 a file holds" );
    case ALTIUM_PCB_LOSS::MODEL_SCALE_NOT_ONE: return wxS( "3D model scale other than 1" );
    case ALTIUM_PCB_LOSS::HIDDEN_MODEL: return wxS( "hidden 3D model" );
    case ALTIUM_PCB_LOSS::EXTRUDED_BODY_WITHOUT_OUTLINE: return wxS( "extruded 3D body with no outline" );
    case ALTIUM_PCB_LOSS::EXTRUDED_BODY_PLACEMENT: return wxS( "extruded 3D body's own offset, rotation or scale" );
    case ALTIUM_PCB_LOSS::EXTRUDED_BODY_MATERIAL: return wxS( "extruded 3D body material other than plastic" );
    case ALTIUM_PCB_LOSS::EMBEDDED_MODEL_FILE_MISSING: return wxS( "embedded 3D model whose file is missing" );
    case ALTIUM_PCB_LOSS::NET_BEYOND_FILE_LIMIT: return wxS( "net beyond the 65534 a file holds" );
    case ALTIUM_PCB_LOSS::FOOTPRINT_BEYOND_FILE_LIMIT:
        return wxS( "footprint beyond the 65534 components a file holds" );
    case ALTIUM_PCB_LOSS::FOOTPRINT_NOT_IN_SCHEMATIC:
        return wxS( "footprint whose part is not in the schematic (not tied to one)" );
    case ALTIUM_PCB_LOSS::ZONE_PRIORITIES: return wxS( "zone priorities (the lowest comes back as 0, the order kept)" );
    case ALTIUM_PCB_LOSS::GROUP: return wxS( "group" );
    case ALTIUM_PCB_LOSS::BOARD_OUTLINE_BEYOND_FIRST: return wxS( "board outline beyond the first" );
    case ALTIUM_PCB_LOSS::NET_CLASS_NAME_WITH_APOSTROPHE:
        return wxS( "net class with an apostrophe in its name (its rules are not written)" );
    case ALTIUM_PCB_LOSS::NET_CLASS_DIFFERENTIAL_PAIR_SIZES: return wxS( "net class differential pair width or gap" );
    case ALTIUM_PCB_LOSS::BOARD_MINIMUM_CLEARANCE_DIFFERS:
        return wxS( "board minimum clearance other than the default net class clearance" );
    case ALTIUM_PCB_LOSS::COPPER_NEAR_UNPLATED_HOLE:
        return wxS( "track, via or pad nearer an unplated hole than Altium's clearance rule, which its rule check "
                    "will name" );
    case ALTIUM_PCB_LOSS::SOLDER_PASTE_MARGIN_RATIO: return wxS( "solder paste margin as a ratio of the pad" );
    case ALTIUM_PCB_LOSS::ZONE_PAD_CONNECTION_DIFFERS:
        return wxS( "zone whose pad connection or thermal relief differs from the common one" );
    case ALTIUM_PCB_LOSS::ZONE_CLEARANCE_DIFFERS: return wxS( "zone clearance other than the most common one" );
    case ALTIUM_PCB_LOSS::ZONE_WITHOUT_OWN_CLEARANCE:
        return wxS( "zone with no clearance of its own (it takes the one of the polygon rule)" );
    case ALTIUM_PCB_LOSS::BOARD_SHAPE_GENERATED:
        return wxS( "board with no outline (a board shape was generated: the box of the items and a 2 mm margin)" );
    case ALTIUM_PCB_LOSS::MODEL_STEP_FILE_NOT_FOUND:
        return wxS( "3D model with no STEP file found to embed (its bodies are written as outlines)" );
    case ALTIUM_PCB_LOSS::LAYER_PAIR_NOT_DECLARED:
        return wxS(
                "layer pair not declared (no free mechanical layer; a flipped part keeps its drawing on one side)" );
    case ALTIUM_PCB_LOSS::CUSTOM_RULES_UNREADABLE:
        return wxS( "custom rules file that cannot be read (none of its rules is written)" );
    case ALTIUM_PCB_LOSS::CUSTOM_RULE_CONSTRAINT: return wxS( "custom rule of a kind the export does not write" );
    case ALTIUM_PCB_LOSS::CUSTOM_RULE_CONDITION: return wxS( "custom rule whose condition Altium cannot say" );
    case ALTIUM_PCB_LOSS::CUSTOM_RULE_ON_LAYERS: return wxS( "custom rule limited to layers" );
    case ALTIUM_PCB_LOSS::CUSTOM_RULE_IGNORED: return wxS( "custom rule whose violations are ignored" );
    case ALTIUM_PCB_LOSS::CUSTOM_RULE_VALUE: return wxS( "custom rule whose value Altium cannot hold" );
    case ALTIUM_PCB_LOSS::CUSTOM_RULE_REJECTED: return wxS( "custom rule DRC ignores" );
    case ALTIUM_PCB_LOSS::COUNT: break;
    }

    return wxEmptyString;
}

#endif // ALTIUM_PCB_LOSSES_H

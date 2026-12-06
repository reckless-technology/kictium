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

#include "drc_rule_kinds.h"

#include <algorithm>
#include <set>

#include <i18n_utility.h>
#include <wx/intl.h>
#include <drc/drc_item.h>

using ID = DRC_RULE_KIND_ID;
using CAT = DRC_RULE_CATEGORY;
using PANEL = DRC_RULE_EDITOR_CONSTRAINT_NAME;


wxString DRC_RULE_KIND::GetName() const
{
    return wxGetTranslation( m_name );
}


wxString DRC_RULE_KIND::GetLongName() const
{
    return wxGetTranslation( m_longName );
}


wxString DRC_RULE_KIND::GetAttributeSummary() const
{
    return wxGetTranslation( m_attributeSummary );
}


wxString DRC_CHECK_ROW::GetName() const
{
    return wxGetTranslation( m_name );
}


namespace
{

/// The catalog, in tree order. A variant's m_variantOf is the kind it restricts; any other kind names itself.
std::vector<DRC_RULE_KIND> buildCatalog()
{
    // clang-format off
    return {
        // Electrical
        { ID::CLEARANCE, CAT::ELECTRICAL, _HKI( "Clearance" ), _HKI( "Clearance Constraint" ), wxT( "Clearance" ),
          _HKI( "Minimum clearance" ), { PANEL::MINIMUM_CLEARANCE }, { CLEARANCE_CONSTRAINT }, {},
          { DRCE_CLEARANCE, DRCE_TRACKS_CROSSING }, false, false, false, ID::CLEARANCE },
        { ID::SHORT_CIRCUIT, CAT::ELECTRICAL, _HKI( "Short-Circuit" ), _HKI( "Short-Circuit Constraint" ),
          wxT( "ShortCircuit" ), _HKI( "Short circuit allowed" ), {}, {}, {}, { DRCE_SHORTING_ITEMS }, false, false,
          true, ID::SHORT_CIRCUIT },
        { ID::UNROUTED_NET, CAT::ELECTRICAL, _HKI( "Un-Routed Net" ), _HKI( "Un-Routed Net Constraint" ),
          wxT( "UnRoutedNet" ), _HKI( "Check for unrouted nets" ), {}, {}, {}, { DRCE_UNCONNECTED_ITEMS }, true,
          false, true, ID::UNROUTED_NET },
        { ID::CREEPAGE_DISTANCE, CAT::ELECTRICAL, _HKI( "Creepage Distance" ), _HKI( "Creepage Distance Constraint" ),
          wxT( "" ), _HKI( "Minimum creepage distance" ), { PANEL::CREEPAGE_DISTANCE }, { CREEPAGE_CONSTRAINT }, {},
          { DRCE_CREEPAGE }, false, true, false, ID::CREEPAGE_DISTANCE },
        { ID::HOLE_CLEARANCE, CAT::ELECTRICAL, _HKI( "Hole Clearance" ), _HKI( "Copper To Hole Clearance Constraint" ),
          wxT( "" ), _HKI( "Minimum copper to hole clearance" ), { PANEL::COPPER_TO_HOLE_CLEARANCE },
          { HOLE_CLEARANCE_CONSTRAINT }, {}, { DRCE_HOLE_CLEARANCE }, false, true, false, ID::HOLE_CLEARANCE },
        { ID::PHYSICAL_CLEARANCE, CAT::ELECTRICAL, _HKI( "Physical Clearance" ),
          _HKI( "Physical Clearance Constraint" ), wxT( "" ), _HKI( "Minimum physical clearance" ),
          { PANEL::PHYSICAL_CLEARANCE }, { PHYSICAL_CLEARANCE_CONSTRAINT, PHYSICAL_HOLE_CLEARANCE_CONSTRAINT }, {}, {},
          false, true, false, ID::PHYSICAL_CLEARANCE },

        // Routing
        { ID::WIDTH, CAT::ROUTING, _HKI( "Width" ), _HKI( "Width Constraint" ), wxT( "Width" ),
          _HKI( "Minimum, preferred and maximum width" ), { PANEL::ROUTING_WIDTH }, { TRACK_WIDTH_CONSTRAINT }, {},
          { DRCE_TRACK_WIDTH }, true, false, false, ID::WIDTH },
        { ID::ROUTING_VIA_STYLE, CAT::ROUTING, _HKI( "Routing Via Style" ), _HKI( "Routing Via Style Constraint" ),
          wxT( "RoutingVias" ), _HKI( "Via diameter and hole size" ),
          { PANEL::VIA_STYLE, PANEL::MINIMUM_VIA_DIAMETER }, { VIA_DIAMETER_CONSTRAINT }, { HOLE_SIZE_CONSTRAINT },
          { DRCE_VIA_DIAMETER }, true, false, false, ID::ROUTING_VIA_STYLE },
        { ID::DIFF_PAIRS_ROUTING, CAT::ROUTING, _HKI( "Differential Pairs Routing" ),
          _HKI( "Differential Pairs Routing Constraint" ), wxT( "DiffPairsRouting" ),
          _HKI( "Pair width, gap and uncoupled length" ), { PANEL::ROUTING_DIFF_PAIR },
          { DIFF_PAIR_GAP_CONSTRAINT, MAX_UNCOUPLED_CONSTRAINT }, { TRACK_WIDTH_CONSTRAINT },
          { DRCE_DP_GAP_OUT_OF_RANGE, DRCE_DP_UNCOUPLED_LENGTH_TOO_LONG }, true, false, false,
          ID::DIFF_PAIRS_ROUTING },

        // Mask
        { ID::SOLDER_MASK_EXPANSION, CAT::MASK, _HKI( "Solder Mask Expansion" ),
          _HKI( "Solder Mask Expansion Constraint" ), wxT( "SolderMaskExpansion" ), _HKI( "Expansion" ),
          { PANEL::SOLDERMASK_EXPANSION }, { SOLDER_MASK_EXPANSION_CONSTRAINT }, {}, {}, true, false, false,
          ID::SOLDER_MASK_EXPANSION },
        { ID::PASTE_MASK_EXPANSION, CAT::MASK, _HKI( "Paste Mask Expansion" ), _HKI( "Paste Mask Expansion Constraint" ),
          wxT( "PasteMaskExpansion" ), _HKI( "Expansion" ), { PANEL::SOLDERPASTE_EXPANSION },
          { SOLDER_PASTE_ABS_MARGIN_CONSTRAINT, SOLDER_PASTE_REL_MARGIN_CONSTRAINT }, {}, {}, true, false, false,
          ID::PASTE_MASK_EXPANSION },

        // Plane
        { ID::POLYGON_CONNECT_STYLE, CAT::PLANE, _HKI( "Polygon Connect Style" ),
          _HKI( "Polygon Connect Style Constraint" ), wxT( "PolygonConnect" ),
          _HKI( "Connect style, relief gap, spoke width and spoke count" ),
          { PANEL::MINIMUM_THERMAL_RELIEF_SPOKE_COUNT },
          { ZONE_CONNECTION_CONSTRAINT, THERMAL_RELIEF_GAP_CONSTRAINT, THERMAL_SPOKE_WIDTH_CONSTRAINT,
            MIN_RESOLVED_SPOKES_CONSTRAINT },
          {}, { DRCE_STARVED_THERMAL }, false, false, false, ID::POLYGON_CONNECT_STYLE },
        { ID::POWER_PLANE_CONNECT_STYLE, CAT::PLANE, _HKI( "Power Plane Connect Style" ),
          _HKI( "Power Plane Connect Style Constraint" ), wxT( "PlaneConnect" ),
          _HKI( "Connect style, relief gap, spoke width and spoke count" ), {}, {},
          { ZONE_CONNECTION_CONSTRAINT, THERMAL_RELIEF_GAP_CONSTRAINT, THERMAL_SPOKE_WIDTH_CONSTRAINT,
            MIN_RESOLVED_SPOKES_CONSTRAINT },
          {}, false, false, false, ID::POLYGON_CONNECT_STYLE },
        { ID::POWER_PLANE_CLEARANCE, CAT::PLANE, _HKI( "Power Plane Clearance" ),
          _HKI( "Power Plane Clearance Constraint" ), wxT( "PlaneClearance" ), _HKI( "Minimum clearance" ), {}, {},
          { CLEARANCE_CONSTRAINT }, {}, false, false, false, ID::CLEARANCE },

        // Manufacturing
        { ID::MINIMUM_ANNULAR_RING, CAT::MANUFACTURING, _HKI( "Minimum Annular Ring" ),
          _HKI( "Minimum Annular Ring Constraint" ), wxT( "MinimumAnnularRing" ), _HKI( "Minimum annular ring" ),
          { PANEL::MINIMUM_ANNULAR_WIDTH }, { ANNULAR_WIDTH_CONSTRAINT }, {}, { DRCE_ANNULAR_WIDTH }, true, false,
          false, ID::MINIMUM_ANNULAR_RING },
        { ID::HOLE_SIZE, CAT::MANUFACTURING, _HKI( "Hole Size" ), _HKI( "Hole Size Constraint" ), wxT( "HoleSize" ),
          _HKI( "Minimum and maximum hole size" ), { PANEL::HOLE_SIZE, PANEL::MINIMUM_DRILL_SIZE },
          { HOLE_SIZE_CONSTRAINT }, {}, { DRCE_DRILL_OUT_OF_RANGE, DRCE_MICROVIA_DRILL_OUT_OF_RANGE }, true, false,
          false, ID::HOLE_SIZE },
        { ID::HOLE_TO_HOLE_CLEARANCE, CAT::MANUFACTURING, _HKI( "Hole To Hole Clearance" ),
          _HKI( "Hole To Hole Clearance Constraint" ), wxT( "HoleToHoleClearance" ),
          _HKI( "Minimum clearance between holes" ), { PANEL::HOLE_TO_HOLE_DISTANCE }, { HOLE_TO_HOLE_CONSTRAINT }, {},
          { DRCE_DRILLED_HOLES_TOO_CLOSE, DRCE_DRILLED_HOLES_COLOCATED }, false, false, false,
          ID::HOLE_TO_HOLE_CLEARANCE },
        { ID::MINIMUM_SOLDER_MASK_SLIVER, CAT::MANUFACTURING, _HKI( "Minimum Solder Mask Sliver" ),
          _HKI( "Minimum Solder Mask Sliver Constraint" ), wxT( "MinimumSolderMaskSliver" ),
          _HKI( "Minimum mask web width" ), { PANEL::MINIMUM_SOLDERMASK_SLIVER },
          { SOLDER_MASK_SLIVER_CONSTRAINT, BRIDGED_MASK_CONSTRAINT }, {}, { DRCE_SOLDERMASK_BRIDGE }, true, false,
          false, ID::MINIMUM_SOLDER_MASK_SLIVER },
        { ID::SILK_TO_SOLDER_MASK_CLEARANCE, CAT::MANUFACTURING, _HKI( "Silk To Solder Mask Clearance" ),
          _HKI( "Silk To Solder Mask Clearance Constraint" ), wxT( "SilkToSolderMaskClearance" ),
          _HKI( "Minimum silk to pad clearance" ), { PANEL::SILK_TO_SOLDERMASK_CLEARANCE }, {},
          { SILK_CLEARANCE_CONSTRAINT }, { DRCE_SILK_MASK_CLEARANCE }, false, false, false, ID::SILK_TO_SILK_CLEARANCE },
        { ID::SILK_TO_SILK_CLEARANCE, CAT::MANUFACTURING, _HKI( "Silk To Silk Clearance" ),
          _HKI( "Silk To Silk Clearance Constraint" ), wxT( "SilkToSilkClearance" ),
          _HKI( "Minimum silk clearance" ), { PANEL::SILK_TO_SILK_CLEARANCE }, { SILK_CLEARANCE_CONSTRAINT }, {},
          { DRCE_SILK_CLEARANCE }, false, false, false, ID::SILK_TO_SILK_CLEARANCE },
        { ID::BOARD_OUTLINE_CLEARANCE, CAT::MANUFACTURING, _HKI( "Board Outline Clearance" ),
          _HKI( "Board Outline Clearance Constraint" ), wxT( "BoardOutlineClearance" ),
          _HKI( "Minimum clearance to the board edge" ), { PANEL::COPPER_TO_EDGE_CLEARANCE },
          { EDGE_CLEARANCE_CONSTRAINT }, {}, { DRCE_EDGE_CLEARANCE, DRCE_SILK_EDGE_CLEARANCE }, false, false, false,
          ID::BOARD_OUTLINE_CLEARANCE },
        { ID::ACUTE_ANGLE, CAT::MANUFACTURING, _HKI( "Acute Angle" ), _HKI( "Acute Angle Constraint" ), wxT( "" ),
          _HKI( "Minimum angle between tracks" ), {}, { TRACK_ANGLE_CONSTRAINT }, {}, { DRCE_TRACK_ANGLE }, true, true,
          false, ID::ACUTE_ANGLE },
        { ID::NET_ANTENNAE, CAT::MANUFACTURING, _HKI( "Net Antennae" ), _HKI( "Net Antennae Constraint" ), wxT( "" ),
          _HKI( "Dangling tracks and vias" ), {}, { VIA_DANGLING_CONSTRAINT }, {},
          { DRCE_DANGLING_VIA, DRCE_DANGLING_TRACK }, true, false, true, ID::NET_ANTENNAE },
        { ID::TEXT_HEIGHT_AND_THICKNESS, CAT::MANUFACTURING, _HKI( "Text Height and Thickness" ),
          _HKI( "Text Height and Thickness Constraint" ), wxT( "" ), _HKI( "Minimum text height and thickness" ),
          { PANEL::MINIMUM_TEXT_HEIGHT_AND_THICKNESS }, { TEXT_HEIGHT_CONSTRAINT, LINE_WIDTH_CONSTRAINT }, {},
          { DRCE_TEXT_HEIGHT, DRCE_LINE_WIDTH }, true, true, false, ID::TEXT_HEIGHT_AND_THICKNESS },
        { ID::CONNECTION_WIDTH, CAT::MANUFACTURING, _HKI( "Connection Width" ), _HKI( "Connection Width Constraint" ),
          wxT( "" ), _HKI( "Minimum connection width" ), { PANEL::MINIMUM_CONNECTION_WIDTH },
          { CONNECTION_WIDTH_CONSTRAINT }, {}, { DRCE_CONNECTION_WIDTH }, true, true, false, ID::CONNECTION_WIDTH },
        { ID::HOLE_ASPECT_RATIO, CAT::MANUFACTURING, _HKI( "Hole Aspect Ratio" ), _HKI( "Hole Aspect Ratio Constraint" ),
          wxT( "" ), _HKI( "Maximum hole aspect ratio" ), { PANEL::HOLE_ASPECT_RATIO },
          { HOLE_ASPECT_RATIO_CONSTRAINT }, {}, { DRCE_HOLE_ASPECT_RATIO }, true, true, false, ID::HOLE_ASPECT_RATIO },
        { ID::MICROVIA_STACK_DEPTH, CAT::MANUFACTURING, _HKI( "Microvia Stack Depth" ),
          _HKI( "Microvia Stack Depth Constraint" ), wxT( "" ), _HKI( "Maximum microvia stack depth" ),
          { PANEL::MICROVIA_STACK_DEPTH }, { MICROVIA_STACK_DEPTH_CONSTRAINT }, {}, { DRCE_MICROVIA_STACK_DEPTH }, true,
          true, false, ID::MICROVIA_STACK_DEPTH },

        // High Speed
        { ID::LENGTH, CAT::HIGH_SPEED, _HKI( "Length" ), _HKI( "Length Constraint" ), wxT( "" ),
          _HKI( "Minimum and maximum length" ), { PANEL::ABSOLUTE_LENGTH },
          { LENGTH_CONSTRAINT, NET_CHAIN_LENGTH_CONSTRAINT }, {}, { DRCE_LENGTH_OUT_OF_RANGE }, true, false, false,
          ID::LENGTH },
        { ID::MATCHED_LENGTH, CAT::HIGH_SPEED, _HKI( "Matched Length" ), _HKI( "Matched Length Constraint" ), wxT( "" ),
          _HKI( "Skew tolerance" ), { PANEL::MATCHED_LENGTH_DIFF_PAIR },
          { SKEW_CONSTRAINT, DIFF_PAIR_INTRA_SKEW_CONSTRAINT }, {}, { DRCE_SKEW_OUT_OF_RANGE }, true, false, false,
          ID::MATCHED_LENGTH },
        { ID::DAISY_CHAIN_STUB_LENGTH, CAT::HIGH_SPEED, _HKI( "Daisy Chain Stub Length" ),
          _HKI( "Daisy Chain Stub Length Constraint" ), wxT( "" ), _HKI( "Maximum stub length" ), {},
          { NET_CHAIN_STUB_LENGTH_CONSTRAINT }, {}, { DRCE_NET_CHAIN_STUB_TOO_LONG }, true, false, false,
          ID::DAISY_CHAIN_STUB_LENGTH },
        { ID::MAXIMUM_VIA_COUNT, CAT::HIGH_SPEED, _HKI( "Maximum Via Count" ), _HKI( "Maximum Via Count Constraint" ),
          wxT( "" ), _HKI( "Maximum number of vias" ), { PANEL::MAXIMUM_VIA_COUNT }, { VIA_COUNT_CONSTRAINT }, {},
          { DRCE_VIA_COUNT_OUT_OF_RANGE }, true, false, false, ID::MAXIMUM_VIA_COUNT },
        { ID::VIAS_UNDER_SMD, CAT::HIGH_SPEED, _HKI( "Vias Under SMD" ), _HKI( "Vias Under SMD Constraint" ),
          wxT( "" ), _HKI( "Vias under SMD pads allowed" ), { PANEL::VIAS_UNDER_SMD }, {}, { DISALLOW_CONSTRAINT }, {},
          true, false, false, ID::VIAS_UNDER_SMD },
        { ID::RETURN_PATH, CAT::HIGH_SPEED, _HKI( "Return Path" ), _HKI( "Return Path Constraint" ), wxT( "" ),
          _HKI( "Reference layer" ), {}, { NET_CHAIN_RETURN_PATH_CONSTRAINT }, {},
          { DRCE_NET_CHAIN_RETURN_PATH_BREAK }, true, true, false, ID::RETURN_PATH },

        // Placement
        { ID::COMPONENT_CLEARANCE, CAT::PLACEMENT, _HKI( "Component Clearance" ),
          _HKI( "Component Clearance Constraint" ), wxT( "ComponentClearance" ),
          _HKI( "Minimum courtyard clearance" ), { PANEL::COURTYARD_CLEARANCE }, { COURTYARD_CLEARANCE_CONSTRAINT }, {},
          { DRCE_OVERLAPPING_FOOTPRINTS }, false, false, false, ID::COMPONENT_CLEARANCE },
        { ID::COMPONENT_ORIENTATIONS, CAT::PLACEMENT, _HKI( "Component Orientations" ),
          _HKI( "Component Orientations Constraint" ), wxT( "" ), _HKI( "Allowed orientations" ),
          { PANEL::ALLOWED_ORIENTATION }, {}, { ASSERTION_CONSTRAINT }, {}, true, false, false,
          ID::COMPONENT_ORIENTATIONS },
        { ID::PERMITTED_LAYERS, CAT::PLACEMENT, _HKI( "Permitted Layers" ), _HKI( "Permitted Layers Constraint" ),
          wxT( "" ), _HKI( "Permitted layers" ), { PANEL::PERMITTED_LAYERS }, {}, { ASSERTION_CONSTRAINT }, {}, true,
          false, false, ID::PERMITTED_LAYERS },

        // Custom
        { ID::CUSTOM, CAT::CUSTOM, _HKI( "Custom" ), _HKI( "Custom Constraint" ), wxT( "" ),
          _HKI( "Constraint text" ), { PANEL::CUSTOM_RULE },
          { ASSERTION_CONSTRAINT, DISALLOW_CONSTRAINT, TRACK_SEGMENT_LENGTH_CONSTRAINT }, {},
          { DRCE_ALLOWED_ITEMS, DRCE_ASSERTION_FAILURE, DRCE_TRACK_SEGMENT_LENGTH }, false, false, false, ID::CUSTOM },
    };
    // clang-format on
}


std::vector<DRC_CHECK_ROW> buildCheckRows()
{
    // clang-format off
    return {
        { _HKI( "Board Outline and Zones" ),
          { DRCE_TEXT_ON_EDGECUTS, DRCE_ZONES_INTERSECT, DRCE_ISOLATED_COPPER, DRCE_INVALID_OUTLINE,
            DRCE_DISABLED_LAYER_ITEM, DRCE_COPPER_OUTSIDE_BOARD, DRCE_COPPER_SLIVER, DRCE_VIA_STITCH_OVERLAP } },
        { _HKI( "Pads and Vias" ),
          { DRCE_PADSTACK, DRCE_PADSTACK_INVALID, DRCE_PAD_TH_WITH_NO_HOLE, DRCE_MALFORMED_MICROVIA_STACK_SPAN,
            DRCE_MICROVIA_STACK_NOT_FILLED, DRCE_MICROVIA_CROSSES_CORE, DRCE_MICROVIA_SPANS_DIELECTRICS,
            DRCE_TRACK_ON_POST_MACHINED_LAYER, DRCE_TRACK_NOT_CENTERED_ON_VIA } },
        { _HKI( "Footprints" ),
          { DRCE_MISSING_COURTYARD, DRCE_MALFORMED_COURTYARD, DRCE_PTH_IN_COURTYARD, DRCE_NPTH_IN_COURTYARD,
            DRCE_FOOTPRINT, DRCE_FOOTPRINT_SCALED_WITH_PADS, DRCE_FOOTPRINT_TYPE_MISMATCH,
            DRCE_LIB_FOOTPRINT_ISSUES, DRCE_LIB_FOOTPRINT_MISMATCH, DRCE_MIRRORED_TEXT_ON_FRONT_LAYER,
            DRCE_UNMIRRORED_TEXT_ON_BACK_LAYER } },
        { _HKI( "Schematic Parity" ),
          { DRCE_MISSING_FOOTPRINT, DRCE_DUPLICATE_FOOTPRINT, DRCE_EXTRA_FOOTPRINT, DRCE_NET_CONFLICT,
            DRCE_SCHEMATIC_PARITY, DRCE_FOOTPRINT_FILTERS, DRCE_SCHEMATIC_FIELDS_PARITY, DRCE_UNRESOLVED_VARIABLE } },
        { _HKI( "Net Chains and Tuning" ),
          { DRCE_NET_CHAIN_TUNING_PROFILES, DRCE_MISSING_TUNING_PROFILE, DRCE_TUNING_PROFILE_IMPLICIT_RULES } },
        { _HKI( "Other" ), { DRCE_GENERIC_WARNING, DRCE_GENERIC_ERROR } },
    };
    // clang-format on
}

} // namespace


const std::vector<DRC_RULE_KIND>& DRC_RULE_KINDS::All()
{
    static const std::vector<DRC_RULE_KIND> catalog = buildCatalog();
    return catalog;
}


const DRC_RULE_KIND& DRC_RULE_KINDS::Get( DRC_RULE_KIND_ID aId )
{
    for( const DRC_RULE_KIND& kind : All() )
    {
        if( kind.m_id == aId )
            return kind;
    }

    return All().back();
}


std::vector<const DRC_RULE_KIND*> DRC_RULE_KINDS::InCategory( DRC_RULE_CATEGORY aCategory )
{
    std::vector<const DRC_RULE_KIND*> result;

    for( const DRC_RULE_KIND& kind : All() )
    {
        if( kind.m_category == aCategory )
            result.push_back( &kind );
    }

    return result;
}


wxString DRC_RULE_KINDS::CategoryName( DRC_RULE_CATEGORY aCategory )
{
    switch( aCategory )
    {
    case CAT::ELECTRICAL: return _( "Electrical" );
    case CAT::ROUTING: return _( "Routing" );
    case CAT::MASK: return _( "Mask" );
    case CAT::PLANE: return _( "Plane" );
    case CAT::MANUFACTURING: return _( "Manufacturing" );
    case CAT::HIGH_SPEED: return _( "High Speed" );
    case CAT::PLACEMENT: return _( "Placement" );
    case CAT::CUSTOM: return _( "Custom" );
    }

    return wxEmptyString;
}


const DRC_RULE_KIND* DRC_RULE_KINDS::FindByName( const wxString& aName )
{
    for( const DRC_RULE_KIND& kind : All() )
    {
        if( aName == kind.m_name )
            return &kind;
    }

    return nullptr;
}


const DRC_RULE_KIND* DRC_RULE_KINDS::FindByAltiumRecordName( const wxString& aRecordName )
{
    if( aRecordName.IsEmpty() )
        return nullptr;

    for( const DRC_RULE_KIND& kind : All() )
    {
        if( aRecordName == kind.m_altiumRecordName )
            return &kind;
    }

    return nullptr;
}


const std::vector<wxString>& DRC_RULE_KINDS::UnsupportedAltiumRecordNames()
{
    static const std::vector<wxString> names = { wxT( "SilkToBoardRegionClearance" ), wxT( "RoutingLayers" ),
                                                 wxT( "UnpouredPolygon" ) };
    return names;
}


const DRC_RULE_KIND& DRC_RULE_KINDS::ForPanelType( DRC_RULE_EDITOR_CONSTRAINT_NAME aPanel )
{
    for( const DRC_RULE_KIND& kind : All() )
    {
        if( std::find( kind.m_panelTypes.begin(), kind.m_panelTypes.end(), aPanel ) != kind.m_panelTypes.end() )
            return kind;
    }

    return Get( ID::CUSTOM );
}


const DRC_RULE_KIND& DRC_RULE_KINDS::ForConstraint( DRC_CONSTRAINT_T aConstraint )
{
    for( const DRC_RULE_KIND& kind : All() )
    {
        if( std::find( kind.m_ownedConstraints.begin(), kind.m_ownedConstraints.end(), aConstraint )
            != kind.m_ownedConstraints.end() )
        {
            return kind;
        }
    }

    return Get( ID::CUSTOM );
}


const DRC_RULE_KIND* DRC_RULE_KINDS::ForViolationCode( int aCode )
{
    for( const DRC_RULE_KIND& kind : All() )
    {
        if( std::find( kind.m_violationCodes.begin(), kind.m_violationCodes.end(), aCode )
            != kind.m_violationCodes.end() )
        {
            return &kind;
        }
    }

    return nullptr;
}


const std::vector<DRC_CHECK_ROW>& DRC_RULE_KINDS::CheckRows()
{
    static const std::vector<DRC_CHECK_ROW> rows = buildCheckRows();
    return rows;
}


bool DRC_RULE_KINDS::IsGeometricViolation( int aCode )
{
    // The check rows' codes that say nothing about where anything is on the board: the whole of Schematic Parity,
    // Net Chains and Tuning and Other, and the Footprints row but for its three courtyard geometry checks
    static const std::set<int> nonGeometric = { DRCE_MISSING_COURTYARD,
                                                DRCE_FOOTPRINT,
                                                DRCE_FOOTPRINT_SCALED_WITH_PADS,
                                                DRCE_FOOTPRINT_TYPE_MISMATCH,
                                                DRCE_LIB_FOOTPRINT_ISSUES,
                                                DRCE_LIB_FOOTPRINT_MISMATCH,
                                                DRCE_MIRRORED_TEXT_ON_FRONT_LAYER,
                                                DRCE_UNMIRRORED_TEXT_ON_BACK_LAYER,
                                                DRCE_MISSING_FOOTPRINT,
                                                DRCE_DUPLICATE_FOOTPRINT,
                                                DRCE_EXTRA_FOOTPRINT,
                                                DRCE_NET_CONFLICT,
                                                DRCE_SCHEMATIC_PARITY,
                                                DRCE_FOOTPRINT_FILTERS,
                                                DRCE_SCHEMATIC_FIELDS_PARITY,
                                                DRCE_UNRESOLVED_VARIABLE,
                                                DRCE_NET_CHAIN_TUNING_PROFILES,
                                                DRCE_MISSING_TUNING_PROFILE,
                                                DRCE_TUNING_PROFILE_IMPLICIT_RULES,
                                                DRCE_GENERIC_WARNING,
                                                DRCE_GENERIC_ERROR };

    return !nonGeometric.contains( aCode );
}


const DRC_CHECK_ROW* DRC_RULE_KINDS::CheckRowForViolationCode( int aCode )
{
    for( const DRC_CHECK_ROW& row : CheckRows() )
    {
        if( std::find( row.m_violationCodes.begin(), row.m_violationCodes.end(), aCode ) != row.m_violationCodes.end() )
            return &row;
    }

    return nullptr;
}


wxString DRC_RULE_KINDS::ViolationClassText( const DRC_RULE_KIND& aKind )
{
    return aKind.GetName() + wxS( " Constraint Violation" );
}


wxString DRC_RULE_KINDS::RuleNameStem( const DRC_RULE_KIND& aKind )
{
    wxString stem;

    for( wxUniChar c : wxString( aKind.m_name ) )
    {
        if( wxIsalnum( c ) )
            stem += c;
    }

    return stem;
}

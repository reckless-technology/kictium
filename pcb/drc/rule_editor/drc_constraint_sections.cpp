/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <drc/rule_editor/drc_constraint_sections.h>

#include <map>

#include <base_units.h>
#include <board_design_settings.h>
#include <drc/drc_constraint_types.h>
#include <drc/rule_editor/drc_re_custom_rule_constraint_data.h>
#include <drc/rule_editor/drc_re_loaded_rule.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_editor_utils.h>
#include <eda_units.h>
#include <netclass.h>
#include <project/net_settings.h>
#include <units_provider.h>
#include <wx/regex.h>


static wxString importGroup( const CONSTRAINT_SECTION& aSection )
{
    return aSection.settingsPage.IsEmpty() ? _( "Constraints" ) : aSection.settingsPage;
}


std::vector<std::pair<wxString, CONSTRAINT_DEFAULT_FIELD>> DRC_CONSTRAINT_SECTIONS::EditedDefaults()
{
    std::vector<std::pair<wxString, CONSTRAINT_DEFAULT_FIELD>> fields;

    for( FAMILY family : { FAMILY::CLEARANCE, FAMILY::TRACKS_AND_VIAS, FAMILY::HOLES, FAMILY::SILKSCREEN,
                           FAMILY::SOLDER_MASK, FAMILY::HIGH_SPEED, FAMILY::FOOTPRINT_RULES } )
    {
        for( const CONSTRAINT_SECTION& section : SectionsFor( family ) )
        {
            wxString group = importGroup( section );

            for( const CONSTRAINT_DEFAULT_FIELD& field : section.defaults )
                fields.emplace_back( group, field );
        }
    }

    return fields;
}


std::optional<CONSTRAINT_SECTION> DRC_CONSTRAINT_SECTIONS::sectionForSetting( const wxString& aSetting )
{
    for( FAMILY family : { FAMILY::CLEARANCE, FAMILY::TRACKS_AND_VIAS, FAMILY::HOLES, FAMILY::SILKSCREEN,
                           FAMILY::SOLDER_MASK, FAMILY::HIGH_SPEED, FAMILY::FOOTPRINT_RULES } )
    {
        for( CONSTRAINT_SECTION& section : SectionsFor( family ) )
        {
            for( const CONSTRAINT_DEFAULT_FIELD& field : section.defaults )
            {
                if( field.settingName == aSetting )
                    return std::move( section );
            }
        }
    }

    return std::nullopt;
}


bool DRC_CONSTRAINT_SECTIONS::RulesCanOverride( const wxString& aSetting, DRC_CONSTRAINT_T* aConstraint )
{
    static const std::map<wxString, DRC_CONSTRAINT_T> constraints = {
        { wxS( "min_clearance" ), CLEARANCE_CONSTRAINT },
        { wxS( "min_hole_clearance" ), HOLE_CLEARANCE_CONSTRAINT },
        { wxS( "min_copper_edge_clearance" ), EDGE_CLEARANCE_CONSTRAINT },
        { wxS( "min_track_width" ), TRACK_WIDTH_CONSTRAINT },
        { wxS( "min_connection" ), CONNECTION_WIDTH_CONSTRAINT },
        { wxS( "min_via_annular_width" ), ANNULAR_WIDTH_CONSTRAINT },
        { wxS( "min_via_diameter" ), VIA_DIAMETER_CONSTRAINT },
        { wxS( "min_through_hole_diameter" ), HOLE_SIZE_CONSTRAINT },
        { wxS( "min_hole_to_hole" ), HOLE_TO_HOLE_CONSTRAINT },
        { wxS( "min_silk_clearance" ), SILK_CLEARANCE_CONSTRAINT },
        { wxS( "min_text_height" ), TEXT_HEIGHT_CONSTRAINT },
        { wxS( "min_silk_line_width" ), LINE_WIDTH_CONSTRAINT },
        { wxS( "solder_mask_expansion" ), SOLDER_MASK_EXPANSION_CONSTRAINT },
        { wxS( "solder_mask_min_width" ), SOLDER_MASK_SLIVER_CONSTRAINT },
        { wxS( "solder_paste_margin" ), SOLDER_PASTE_ABS_MARGIN_CONSTRAINT }
    };

    auto it = constraints.find( aSetting );

    if( it == constraints.end() )
        return false;

    if( aConstraint )
        *aConstraint = it->second;

    return true;
}


std::optional<DRC_RULE_KIND_ID> DRC_CONSTRAINT_SECTIONS::KindFor( DRC_RULE_EDITOR_CONSTRAINT_NAME aType )
{
    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::ForPanelType( aType );

    // A type no kind lists falls to the Custom kind, which is not the page of any constraint
    if( kind.m_id == DRC_RULE_KIND_ID::CUSTOM )
        return std::nullopt;

    return kind.m_id;
}


std::optional<DRC_RULE_KIND_ID> DRC_CONSTRAINT_SECTIONS::KindEditingDefault( const wxString& aSetting )
{
    std::optional<CONSTRAINT_SECTION> section = sectionForSetting( aSetting );

    if( !section || !section->ruleType )
        return std::nullopt;

    return KindFor( *section->ruleType );
}


namespace
{

std::map<int, std::vector<wxString>> groupByValue( const std::function<std::optional<int>( const NETCLASS& )>& aValue,
                                                   const NET_SETTINGS& aNetSettings )
{
    std::map<int, std::vector<wxString>> byValue;

    auto collect = [&]( const std::shared_ptr<NETCLASS>& aNetclass )
    {
        if( !aNetclass )
            return;

        if( std::optional<int> value = aValue( *aNetclass ) )
            byValue[*value].push_back( aNetclass->GetName() );
    };

    collect( aNetSettings.GetDefaultNetclass() );

    for( const auto& [name, netclass] : aNetSettings.GetNetclasses() )
        collect( netclass );

    return byValue;
}

} // namespace


std::map<int, std::vector<wxString>> DRC_CONSTRAINT_SECTIONS::NetclassValuesFor( const wxString&     aSetting,
                                                                                 const NET_SETTINGS& aNetSettings )
{
    std::optional<CONSTRAINT_SECTION> section = sectionForSetting( aSetting );

    if( !section || !section->netclassValue )
        return {};

    return groupByValue( section->netclassValue, aNetSettings );
}


std::vector<CONSTRAINT_SECTION> DRC_CONSTRAINT_SECTIONS::SectionsFor( FAMILY aFamily )
{
    using BDS = BOARD_DESIGN_SETTINGS;

    auto clearance = []( const NETCLASS& aNetclass )
    {
        return aNetclass.GetClearanceOpt();
    };
    auto trackWidth = []( const NETCLASS& aNetclass )
    {
        return aNetclass.GetTrackWidthOpt();
    };
    auto viaDiameter = []( const NETCLASS& aNetclass )
    {
        return aNetclass.GetViaDiameterOpt();
    };
    auto viaDrill = []( const NETCLASS& aNetclass )
    {
        return aNetclass.GetViaDrillOpt();
    };

    switch( aFamily )
    {
    case FAMILY::CLEARANCE:
        return { { _( "Minimum clearance" ),
                   { { _( "Board default:" ), &BDS::m_MinClearance, wxS( "min_clearance" ) } },
                   MINIMUM_CLEARANCE,
                   clearance },
                 { _( "Copper to hole clearance" ),
                   { { _( "Board default:" ), &BDS::m_HoleClearance, wxS( "min_hole_clearance" ) } },
                   COPPER_TO_HOLE_CLEARANCE,
                   {} },
                 { _( "Copper to edge clearance" ),
                   { { _( "Board default:" ), &BDS::m_CopperEdgeClearance, wxS( "min_copper_edge_clearance" ) } },
                   COPPER_TO_EDGE_CLEARANCE,
                   {} },
                 { _( "Physical clearance" ), {}, PHYSICAL_CLEARANCE, {} },
                 { _( "Creepage distance" ), {}, CREEPAGE_DISTANCE, {} },
                 { _( "Minimum thermal relief spoke count" ),
                   { { _( "Board default:" ), &BDS::m_MinResolvedSpokes, wxS( "min_resolved_spokes" ),
                       CONSTRAINT_VALUE::COUNT } },
                   MINIMUM_THERMAL_RELIEF_SPOKE_COUNT,
                   {} } };

    case FAMILY::TRACKS_AND_VIAS:
        return { { _( "Minimum track width" ),
                   { { _( "Board default:" ), &BDS::m_TrackMinWidth, wxS( "min_track_width" ) } },
                   ROUTING_WIDTH,
                   trackWidth,
                   wxEmptyString,
                   NETCLASS_CONSTRAINT_PART::OPTIMUM },
                 { _( "Minimum connection width" ),
                   { { _( "Board default:" ), &BDS::m_MinConn, wxS( "min_connection" ) } },
                   MINIMUM_CONNECTION_WIDTH,
                   {} },
                 { _( "Minimum annular width" ),
                   { { _( "Board default:" ), &BDS::m_ViasMinAnnularWidth, wxS( "min_via_annular_width" ) } },
                   MINIMUM_ANNULAR_WIDTH,
                   {} },
                 { _( "Minimum via diameter" ),
                   { { _( "Board default:" ), &BDS::m_ViasMinSize, wxS( "min_via_diameter" ) },
                     { _( "Microvia default:" ), &BDS::m_MicroViasMinSize, wxS( "min_microvia_diameter" ) } },
                   MINIMUM_VIA_DIAMETER,
                   viaDiameter,
                   wxEmptyString,
                   NETCLASS_CONSTRAINT_PART::OPTIMUM },
                 { _( "Via style" ), {}, VIA_STYLE, {} },
                 { _( "Maximum via count" ), {}, MAXIMUM_VIA_COUNT, {} } };

    case FAMILY::HOLES:
        return { { _( "Minimum drill size" ),
                   { { _( "Board default:" ), &BDS::m_MinThroughDrill, wxS( "min_through_hole_diameter" ) },
                     { _( "Microvia default:" ), &BDS::m_MicroViasMinDrill, wxS( "min_microvia_drill" ) } },
                   MINIMUM_DRILL_SIZE,
                   viaDrill,
                   wxEmptyString,
                   NETCLASS_CONSTRAINT_PART::OPTIMUM },
                 { _( "Hole size" ), {}, HOLE_SIZE, {} },
                 { _( "Hole to hole clearance" ),
                   { { _( "Board default:" ), &BDS::m_HoleToHoleMin, wxS( "min_hole_to_hole" ) } },
                   HOLE_TO_HOLE_DISTANCE,
                   {} },
                 { _( "Microvia stack depth" ), {}, MICROVIA_STACK_DEPTH, {} },
                 { _( "Hole aspect ratio" ), {}, HOLE_ASPECT_RATIO, {} } };

    case FAMILY::SILKSCREEN:
        return { { _( "Silk to silk clearance" ),
                   { { _( "Board default:" ), &BDS::m_SilkClearance, wxS( "min_silk_clearance" ) } },
                   SILK_TO_SILK_CLEARANCE,
                   {} },
                 { _( "Minimum text height and thickness" ),
                   { { _( "Minimum text height:" ), &BDS::m_MinSilkTextHeight, wxS( "min_text_height" ) },
                     { _( "Minimum line width:" ), &BDS::m_MinSilkLineWidth, wxS( "min_silk_line_width" ) } },
                   MINIMUM_TEXT_HEIGHT_AND_THICKNESS,
                   {} },
                 { _( "Silk to solder mask clearance" ), {}, SILK_TO_SOLDERMASK_CLEARANCE, {} } };

    case FAMILY::HIGH_SPEED:
        return { { _( "Matched length for differential pairs" ), {}, MATCHED_LENGTH_DIFF_PAIR, {} },
                 { _( "Absolute length" ), {}, ABSOLUTE_LENGTH, {} },
                 { _( "Differential pair routing" ), {}, ROUTING_DIFF_PAIR, {} } };

    case FAMILY::SOLDER_MASK:
        return { { _( "Solder mask expansion" ),
                   { { _( "Board default:" ), &BDS::m_SolderMaskExpansion, wxS( "solder_mask_expansion" ) } },
                   SOLDERMASK_EXPANSION,
                   {},
                   _( "Solder Mask/Paste" ) },
                 { _( "Minimum solder mask sliver" ),
                   { { _( "Board default:" ), &BDS::m_SolderMaskMinWidth, wxS( "solder_mask_min_width" ) } },
                   MINIMUM_SOLDERMASK_SLIVER,
                   {},
                   _( "Solder Mask/Paste" ) },
                 { _( "Solder paste expansion" ),
                   { { _( "Board default:" ), &BDS::m_SolderPasteMargin, wxS( "solder_paste_margin" ) } },
                   SOLDERPASTE_EXPANSION,
                   {},
                   _( "Solder Mask/Paste" ) } };

    case FAMILY::FOOTPRINT_RULES:
        return { { _( "Permitted layers" ), {}, PERMITTED_LAYERS, {} },
                 { _( "Allowed orientation" ), {}, ALLOWED_ORIENTATION, {} },
                 { _( "Vias under SMD pads" ), {}, VIAS_UNDER_SMD, {} },
                 { _( "Courtyard clearance" ), {}, COURTYARD_CLEARANCE, {} } };
    }

    return {};
}


wxString DRC_CONSTRAINT_SECTIONS::inUserUnits( const wxString& aClause, UNITS_PROVIDER* aUnits )
{
    // Rule text carries the units it was typed with. Show every number the way the rest of the
    // page shows one, so a column read down does not mix "0.25mm" with "0.13 mm".
    static wxRegEx units( wxS( "([0-9]+(\\.[0-9]+)?)(mm|um|mil|in)\\b" ), wxRE_ADVANCED );

    wxString result;
    wxString rest = aClause;

    while( units.Matches( rest ) )
    {
        size_t start, length;
        units.GetMatch( &start, &length );

        double value =
                EDA_UNIT_UTILS::UI::DoubleValueFromString( pcbIUScale, EDA_UNITS::MM, units.GetMatch( rest, 0 ) );

        result << rest.Left( start ) << aUnits->StringFromValue( value, true );
        rest = rest.Mid( start + length );
    }

    return result + rest;
}


wxString DRC_CONSTRAINT_SECTIONS::ConstraintText( const DRC_RE_LOADED_PANEL_ENTRY& aEntry,
                                                  DRC_RULE_EDITOR_CONSTRAINT_NAME aType, UNITS_PROVIDER* aUnits )
{
    if( aEntry.panelType == CUSTOM_RULE )
    {
        auto     custom = std::dynamic_pointer_cast<DRC_RE_CUSTOM_RULE_CONSTRAINT_DATA>( aEntry.constraintData );
        wxString text = custom ? custom->GetRuleText() : aEntry.originalRuleText;
        wxString code = DRC_RULE_EDITOR_UTILS::ConstraintToKicadDrc( aType );
        size_t   start = DRC_RULE_DOCUMENT::FindConstraintClause( text, code );

        if( start == wxString::npos )
            return _( "Custom rule" );

        size_t body = start + wxString( wxS( "(constraint" ) ).length();

        while( body < text.length() && wxIsspace( text[body] ) )
            body++;

        body += code.length();

        int depth = 0;

        for( size_t i = start; i < text.length(); ++i )
        {
            if( text[i] == '(' )
                depth++;
            else if( text[i] == ')' && --depth == 0 )
            {
                wxString clause = text.Mid( body, i - body );
                clause.Replace( wxS( "\n" ), wxS( " " ) );
                clause.Replace( wxS( "\t" ), wxS( " " ) );
                return inUserUnits( clause.Trim( true ).Trim( false ), aUnits ) + _( "  (text rule)" );
            }
        }

        return _( "Custom rule" );
    }

    RULE_GENERATION_CONTEXT context;
    context.ruleName = aEntry.ruleName;
    context.conditionExpression = aEntry.condition;
    context.constraintCode = DRC_RULE_EDITOR_UTILS::ConstraintToKicadDrc( aType );

    const wxString        opener = wxS( "(constraint " );
    std::vector<wxString> clauses = aEntry.constraintData->GetConstraintClauses( context );
    wxString              text;

    for( wxString clause : clauses )
    {
        if( clause.StartsWith( opener ) && clause.EndsWith( wxS( ")" ) ) )
        {
            wxString body = clause.Mid( opener.length(), clause.length() - opener.length() - 1 );
            wxString code = body.BeforeFirst( ' ' );
            wxString rest = body.AfterFirst( ' ' );

            clause = clauses.size() > 1 ? code + wxS( " " ) + rest : rest;
        }

        if( !text.IsEmpty() )
            text << wxS( "  " );

        text << clause;
    }

    return inUserUnits( text, aUnits );
}

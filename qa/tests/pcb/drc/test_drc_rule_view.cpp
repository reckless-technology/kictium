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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <filesystem>
#include <memory>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_rule_condition.h>
#include <drc/drc_rule_parser.h>
#include <pcb_utils/board_file_utils.h>
#include <drc/rule_editor/drc_re_loaded_rule.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_editor_utils.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <netclass.h>
#include <netinfo.h>
#include <pcb_track.h>
#include <project/net_settings.h>

#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/dir.h>


namespace
{

const wxString THREE_CLEARANCE_RULES = wxS( "(version 2)\n"
                                            "(rule \"first\"\n"
                                            "\t# the first rule\n"
                                            "\t(constraint clearance (min 0.3mm))\n"
                                            "\t(condition \"A.NetClass == 'HV'\"))\n"
                                            "(rule \"second\"\n"
                                            "\t(constraint clearance (min 0.4mm))\n"
                                            "\t(condition \"A.NetName == 'GND' && B.hasNetclass('LV')\"))\n"
                                            "(rule \"third\"\n"
                                            "\t(layer \"F.Cu\")\n"
                                            "\t(constraint clearance (min 0.1mm)))\n"
                                            "(rule \"hole\"\n"
                                            "\t(constraint hole_size (min 0.2mm)))\n" );


/// A board with a default class at 0.2 mm and the classes HV (0.5 mm, track width 0.25 mm) and LV (0.3 mm)
struct VIEW_FIXTURE
{
    VIEW_FIXTURE() :
            m_document( &m_board )
    {
        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

        if( !settings.m_NetSettings )
            settings.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        settings.m_NetSettings->GetDefaultNetclass()->SetClearance( pcbIUScale.mmToIU( 0.2 ) );

        auto highVoltage = std::make_shared<NETCLASS>( wxS( "HV" ) );
        highVoltage->SetClearance( pcbIUScale.mmToIU( 0.5 ) );
        highVoltage->SetTrackWidth( pcbIUScale.mmToIU( 0.25 ) );
        settings.m_NetSettings->SetNetclass( wxS( "HV" ), highVoltage );

        auto lowVoltage = std::make_shared<NETCLASS>( wxS( "LV" ) );
        lowVoltage->SetClearance( pcbIUScale.mmToIU( 0.3 ) );
        settings.m_NetSettings->SetNetclass( wxS( "LV" ), lowVoltage );

        m_document.SetText( THREE_CLEARANCE_RULES );
    }

    BOARD             m_board;
    DRC_RULE_DOCUMENT m_document;
};


int mm( double aValue )
{
    return pcbIUScale.mmToIU( aValue );
}

} // namespace


BOOST_AUTO_TEST_SUITE( DRC_RULE_VIEW_TESTS )


BOOST_FIXTURE_TEST_CASE( ClearanceRowsAreInTheOrderTheEngineReadsThem, VIEW_FIXTURE )
{
    DRC_RULE_VIEW view( &m_board, &m_document );

    std::vector<int> rows = view.RowsOfKind( DRC_RULE_KIND_ID::CLEARANCE );

    BOOST_REQUIRE_EQUAL( rows.size(), 6u );

    const std::vector<wxString> names = { wxS( "third" ),        wxS( "second" ),       wxS( "first" ),
                                          wxS( "Clearance_HV" ), wxS( "Clearance_LV" ), wxS( "Clearance" ) };

    for( size_t i = 0; i < rows.size(); ++i )
    {
        const DRC_RULE_ROW& row = view.Rows()[rows[i]];

        BOOST_TEST_CONTEXT( names[i] )
        {
            BOOST_CHECK_EQUAL( row.m_name, names[i] );
            BOOST_CHECK_EQUAL( row.m_priority, (int) i + 1 );
        }
    }

    const DRC_RULE_ROW& third = view.Rows()[rows[0]];
    BOOST_CHECK( third.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE );
    BOOST_CHECK_EQUAL( third.m_firstScopeText, wxS( "OnLayer('F.Cu')" ) );
    BOOST_CHECK_EQUAL( third.m_secondScopeText, wxS( "All" ) );
    BOOST_CHECK_EQUAL( third.m_attributeSummary, wxS( "Clearance = 0.1mm" ) );
    BOOST_CHECK( third.CanBeRemoved() );

    const DRC_RULE_ROW& second = view.Rows()[rows[1]];
    BOOST_CHECK_EQUAL( second.m_firstScopeText, wxS( "InNet('GND')" ) );
    BOOST_CHECK_EQUAL( second.m_secondScopeText, wxS( "InNetClass('LV')" ) );
    BOOST_CHECK( !second.m_scopes.m_isFullQuery );

    const DRC_RULE_ROW& first = view.Rows()[rows[2]];
    BOOST_CHECK_EQUAL( first.m_firstScopeText, wxS( "InNetClass('HV')" ) );
    BOOST_CHECK_EQUAL( first.m_comment, wxS( "the first rule" ) );
    BOOST_CHECK_EQUAL( first.m_attributeSummary, wxS( "Clearance = 0.3mm" ) );

    const DRC_RULE_ROW& highVoltage = view.Rows()[rows[3]];
    BOOST_CHECK( highVoltage.m_source == DRC_RULE_ROW_SOURCE::NET_CLASS );
    BOOST_CHECK_EQUAL( highVoltage.m_firstScopeText, wxS( "InNetClass('HV')" ) );
    BOOST_CHECK_EQUAL( highVoltage.m_attributeSummary, wxS( "Clearance = 0.5mm" ) );
    BOOST_CHECK_EQUAL( highVoltage.m_sourceNote, wxS( "Value of net class HV" ) );
    BOOST_CHECK( !highVoltage.CanBeRemoved() );

    const DRC_RULE_ROW& defaultRow = view.Rows()[rows[5]];
    BOOST_CHECK( defaultRow.m_source == DRC_RULE_ROW_SOURCE::BOARD_DEFAULT );
    BOOST_CHECK_EQUAL( defaultRow.m_firstScopeText, wxS( "All" ) );
    BOOST_CHECK_EQUAL( defaultRow.m_attributeSummary, wxS( "Clearance = 0.2mm" ) );
    BOOST_CHECK( !defaultRow.CanBeRemoved() );
}


BOOST_FIXTURE_TEST_CASE( OtherKindsGetTheirOwnRows, VIEW_FIXTURE )
{
    DRC_RULE_VIEW view( &m_board, &m_document );

    // The rule for hole size is in its kind and not in Clearance
    std::vector<int> holeRows = view.RowsOfKind( DRC_RULE_KIND_ID::HOLE_SIZE );

    BOOST_REQUIRE_EQUAL( holeRows.size(), 2u );
    BOOST_CHECK_EQUAL( view.Rows()[holeRows[0]].m_name, wxS( "hole" ) );
    BOOST_CHECK_EQUAL( view.Rows()[holeRows[1]].m_name, wxS( "HoleSize" ) );
    BOOST_CHECK_EQUAL( view.Rows()[holeRows[0]].m_secondScopeText, wxString() );

    // Width has a row for each net class, and the board minimum
    std::vector<int> widthRows = view.RowsOfKind( DRC_RULE_KIND_ID::WIDTH );

    BOOST_REQUIRE_EQUAL( widthRows.size(), 3u );
    BOOST_CHECK_EQUAL( view.Rows()[widthRows[0]].m_name, wxS( "Width_HV" ) );
    BOOST_CHECK_EQUAL( view.Rows()[widthRows[0]].m_attributeSummary, wxS( "Preferred width = 0.25mm" ) );
    BOOST_CHECK_EQUAL( view.Rows()[widthRows[1]].m_name, wxS( "Width_LV" ) );
    BOOST_CHECK_EQUAL( view.Rows()[widthRows[2]].m_name, wxS( "Width" ) );

    // A kind the engine always checks has one fixed row
    std::vector<int> shortRows = view.RowsOfKind( DRC_RULE_KIND_ID::SHORT_CIRCUIT );

    BOOST_REQUIRE_EQUAL( shortRows.size(), 1u );
    BOOST_CHECK( view.Rows()[shortRows[0]].m_source == DRC_RULE_ROW_SOURCE::FIXED );
    BOOST_CHECK_EQUAL( view.Rows()[shortRows[0]].m_attributeSummary, wxS( "Not Allowed" ) );
    BOOST_CHECK( !view.Rows()[shortRows[0]].CanBeRemoved() );
}


BOOST_FIXTURE_TEST_CASE( EditingANetClassRowChangesTheClassAndNotTheFile, VIEW_FIXTURE )
{
    DRC_RULE_VIEW view( &m_board, &m_document );

    const wxString textBefore = m_document.GetText();
    const bool     wasModified = m_document.IsModified();

    int highVoltageRow = -1;

    for( int index : view.RowsOfKind( DRC_RULE_KIND_ID::CLEARANCE ) )
    {
        if( view.Rows()[index].m_name == wxS( "Clearance_HV" ) )
            highVoltageRow = index;
    }

    BOOST_REQUIRE_GE( highVoltageRow, 0 );
    BOOST_REQUIRE( view.SetValue( highVoltageRow, 0, mm( 0.6 ) ) );

    const auto& classes = m_board.GetDesignSettings().m_NetSettings->GetNetclasses();
    BOOST_CHECK_EQUAL( classes.at( wxS( "HV" ) )->GetClearance(), mm( 0.6 ) );
    BOOST_CHECK_EQUAL( classes.at( wxS( "LV" ) )->GetClearance(), mm( 0.3 ) );

    BOOST_CHECK_EQUAL( m_document.IsModified(), wasModified );
    BOOST_CHECK_EQUAL( m_document.GetText(), textBefore );

    // The rows were built again from the changed class
    int rebuilt = -1;

    for( int index : view.RowsOfKind( DRC_RULE_KIND_ID::CLEARANCE ) )
    {
        if( view.Rows()[index].m_name == wxS( "Clearance_HV" ) )
            rebuilt = index;
    }

    BOOST_REQUIRE_GE( rebuilt, 0 );
    BOOST_CHECK_EQUAL( view.Rows()[rebuilt].m_attributeSummary, wxS( "Clearance = 0.6mm" ) );
}


BOOST_FIXTURE_TEST_CASE( EditingADefaultRowChangesTheBoardSettings, VIEW_FIXTURE )
{
    DRC_RULE_VIEW view( &m_board, &m_document );

    const bool wasModified = m_document.IsModified();

    auto rowNamed = [&]( DRC_RULE_KIND_ID aKind, const wxString& aName )
    {
        for( int index : view.RowsOfKind( aKind ) )
        {
            if( view.Rows()[index].m_name == aName )
                return index;
        }

        return -1;
    };

    // The default class's clearance is the Clearance default
    int clearanceRow = rowNamed( DRC_RULE_KIND_ID::CLEARANCE, wxS( "Clearance" ) );
    BOOST_REQUIRE_GE( clearanceRow, 0 );
    BOOST_REQUIRE( view.SetValue( clearanceRow, 0, mm( 0.25 ) ) );
    BOOST_CHECK_EQUAL( m_board.GetDesignSettings().m_NetSettings->GetDefaultNetclass()->GetClearance(), mm( 0.25 ) );

    // The others are board settings
    int widthRow = rowNamed( DRC_RULE_KIND_ID::WIDTH, wxS( "Width" ) );
    BOOST_REQUIRE_GE( widthRow, 0 );
    BOOST_REQUIRE( view.SetValue( widthRow, 0, mm( 0.15 ) ) );
    BOOST_CHECK_EQUAL( m_board.GetDesignSettings().m_TrackMinWidth, mm( 0.15 ) );

    int annularRow = rowNamed( DRC_RULE_KIND_ID::MINIMUM_ANNULAR_RING, wxS( "MinimumAnnularRing" ) );
    BOOST_REQUIRE_GE( annularRow, 0 );
    BOOST_REQUIRE( view.SetValue( annularRow, 0, mm( 0.2 ) ) );
    BOOST_CHECK_EQUAL( m_board.GetDesignSettings().m_ViasMinAnnularWidth, mm( 0.2 ) );

    BOOST_CHECK_EQUAL( m_document.IsModified(), wasModified );

    // A rule of the file, a fixed row and a value that is not there cannot be set
    int ruleRow = rowNamed( DRC_RULE_KIND_ID::CLEARANCE, wxS( "first" ) );
    BOOST_REQUIRE_GE( ruleRow, 0 );
    BOOST_CHECK( !view.SetValue( ruleRow, 0, mm( 1 ) ) );
    BOOST_CHECK( !view.SetValue( clearanceRow, 5, mm( 1 ) ) );
    BOOST_CHECK( !view.SetValue( 9999, 0, mm( 1 ) ) );
}


BOOST_AUTO_TEST_CASE( SplitRulesAreOneRowPerKind )
{
    BOARD             board;
    DRC_RULE_DOCUMENT document( &board );

    document.SetText( wxS( "(version 2)\n"
                           "(rule \"under_fpga\"\n"
                           "\t(constraint clearance (min 0.1mm))\n"
                           "\t(constraint hole_size (min 0.2mm))\n"
                           "\t(condition \"A.intersectsArea('underFPGA')\"))\n" ) );

    DRC_RULE_VIEW view( &board, &document );

    std::vector<int> clearance = view.RowsOfKind( DRC_RULE_KIND_ID::CLEARANCE );
    std::vector<int> holes = view.RowsOfKind( DRC_RULE_KIND_ID::HOLE_SIZE );

    BOOST_REQUIRE_GE( clearance.size(), 1u );
    BOOST_REQUIRE_GE( holes.size(), 1u );

    const DRC_RULE_ROW& clearanceRow = view.Rows()[clearance.front()];
    const DRC_RULE_ROW& holeRow = view.Rows()[holes.front()];

    // The rows share the name and the scope and each shows its own constraint
    BOOST_CHECK_EQUAL( clearanceRow.m_name, wxS( "under_fpga" ) );
    BOOST_CHECK_EQUAL( holeRow.m_name, wxS( "under_fpga" ) );
    BOOST_CHECK_EQUAL( clearanceRow.m_firstScopeText, holeRow.m_firstScopeText );
    BOOST_CHECK_EQUAL( clearanceRow.m_firstScopeText, wxS( "A.intersectsArea('underFPGA')" ) );
    BOOST_CHECK_EQUAL( clearanceRow.m_attributeSummary, wxS( "Clearance = 0.1mm" ) );
    BOOST_CHECK_EQUAL( holeRow.m_attributeSummary, wxS( "Hole size = 0.2mm" ) );
}


BOOST_AUTO_TEST_CASE( TheEngineAnswersTheRulesValueOnceTheFloorIsLowered )
{
    BOARD board;

    board.SetCopperLayerCount( 2 );

    NETINFO_ITEM* netA = new NETINFO_ITEM( &board, wxS( "A" ), 1 );
    NETINFO_ITEM* netB = new NETINFO_ITEM( &board, wxS( "B" ), 2 );

    board.Add( netA );
    board.Add( netB );

    auto addTrack = [&]( int aY, NETINFO_ITEM* aNet )
    {
        PCB_TRACK* track = new PCB_TRACK( &board );

        track->SetLayer( F_Cu );
        track->SetStart( VECTOR2I( 0, aY ) );
        track->SetEnd( VECTOR2I( mm( 5 ), aY ) );
        track->SetWidth( mm( 0.2 ) );
        track->SetNet( aNet );
        board.Add( track );
        return track;
    };

    PCB_TRACK* first = addTrack( 0, netA );
    PCB_TRACK* second = addTrack( mm( 0.5 ), netB );

    BOARD_DESIGN_SETTINGS& settings = board.GetDesignSettings();

    if( !settings.m_NetSettings )
        settings.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

    settings.m_NetSettings->GetDefaultNetclass()->SetClearance( mm( 0.2 ) );
    settings.m_MinClearance = mm( 0.2 );

    // The rule asks for 0.1 mm of clearance everywhere
    wxFileName rulesFile( wxFileName::GetTempDir(), wxS( "floor_test_rules.kicad_dru" ) );

    {
        wxFFile file( rulesFile.GetFullPath(), wxS( "w" ) );

        file.Write( wxS( "(version 1)\n(rule \"low\"\n\t(constraint clearance (min 0.1mm)))\n" ) );
    }

    settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( &board, &settings );
    settings.m_DRCEngine->InitEngine( rulesFile );

    // The engine answers the rule's value; the router takes the larger of that and the board minimum, so a rule under
    // the minimum is enforced at the minimum there (router_tool.cpp, "constraint.m_Value.Min() >= bds.m_MinClearance")
    int ruleValue = settings.m_DRCEngine->EvalRules( CLEARANCE_CONSTRAINT, first, second, F_Cu ).GetValue().Min();

    BOOST_CHECK_EQUAL( ruleValue, mm( 0.1 ) );
    BOOST_CHECK_LT( ruleValue, settings.m_MinClearance );

    DRC_RULE_DOCUMENT document( &board );

    document.SetText( wxS( "(version 1)\n(rule \"low\"\n\t(constraint clearance (min 0.1mm)))\n" ) );

    DRC_RULE_VIEW view( &board, &document );

    BOOST_REQUIRE_EQUAL( view.ApplyFloors( settings ).size(), 1u );
    settings.m_DRCEngine->InitEngine( rulesFile );

    // With the floor lowered to the rule, the engine still answers the rule's value and nothing clamps it
    ruleValue = settings.m_DRCEngine->EvalRules( CLEARANCE_CONSTRAINT, first, second, F_Cu ).GetValue().Min();

    BOOST_CHECK_EQUAL( ruleValue, mm( 0.1 ) );
    BOOST_CHECK_GE( ruleValue, settings.m_MinClearance );

    wxRemoveFile( rulesFile.GetFullPath() );
}


BOOST_AUTO_TEST_CASE( EveryAttributeSummaryIsOneForm )
{
    BOARD             board;
    DRC_RULE_DOCUMENT document( &board );

    document.SetText( wxS( "(version 2)\n"
                           "(rule \"width\"\n"
                           "\t(constraint track_width (min 0.2mm) (opt 0.25mm) (max 1mm)))\n"
                           "(rule \"zone\"\n"
                           "\t(constraint zone_connection solid))\n"
                           "(rule \"gap\"\n"
                           "\t(constraint clearance (min 12mil)))\n" ) );

    DRC_RULE_VIEW view( &board, &document );

    auto summaryOf = [&]( const wxString& aName )
    {
        for( const DRC_RULE_ROW& row : view.Rows() )
        {
            if( row.m_name == aName && row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
                return row.m_attributeSummary;
        }

        return wxString( wxS( "missing" ) );
    };

    BOOST_CHECK_EQUAL( summaryOf( wxS( "width" ) ), wxS( "Min = 0.2mm, Pref = 0.25mm, Max = 1mm" ) );
    BOOST_CHECK_EQUAL( summaryOf( wxS( "zone" ) ), wxS( "Zone connection = solid" ) );
    BOOST_CHECK_EQUAL( summaryOf( wxS( "gap" ) ), wxS( "Clearance = 0.3048mm" ) );

    // In mils the same rules read in mils, and a net class row reads like a rule
    view.SetUnits( EDA_UNITS::MILS );
    BOOST_CHECK_EQUAL( summaryOf( wxS( "gap" ) ), wxS( "Clearance = 12mil" ) );
    BOOST_CHECK_EQUAL( summaryOf( wxS( "width" ) ), wxS( "Min = 7.87402mil, Pref = 9.84252mil, Max = 39.37008mil" ) );

    for( const DRC_RULE_ROW& row : view.Rows() )
    {
        if( row.m_source != DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && !row.m_values.empty() )
            BOOST_CHECK_MESSAGE( row.m_attributeSummary.Contains( wxS( " = " ) )
                                         && row.m_attributeSummary.Contains( wxS( "mil" ) ),
                                 row.m_name << ": " << row.m_attributeSummary );
    }
}


BOOST_FIXTURE_TEST_CASE( ARuleBelowTheBoardMinimumLowersItAndNothingRaisesIt, VIEW_FIXTURE )
{
    BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

    settings.m_MinClearance = mm( 0.2 );
    settings.m_HoleClearance = mm( 0.25 );

    DRC_RULE_VIEW view( &m_board, &m_document );

    // "third" asks 0.1 mm of clearance, below the board's 0.2 mm; no rule sets a hole clearance
    std::vector<DRC_FLOOR_CHANGE> changes = view.FloorChanges( settings );

    BOOST_REQUIRE_EQUAL( changes.size(), 1u );
    BOOST_CHECK_EQUAL( changes[0].m_current, mm( 0.2 ) );
    BOOST_CHECK_EQUAL( changes[0].m_lowered, mm( 0.1 ) );

    view.ApplyFloors( settings );
    BOOST_CHECK_EQUAL( settings.m_MinClearance, mm( 0.1 ) );
    BOOST_CHECK_EQUAL( settings.m_HoleClearance, mm( 0.25 ) );
    BOOST_CHECK( view.FloorChanges( settings ).empty() );

    // A disabled rule does not lower it, and a rule above it never raises it
    settings.m_MinClearance = mm( 0.2 );

    for( size_t i = 0; i < m_document.Entries().size(); ++i )
    {
        if( m_document.Entries()[i].ruleName == wxS( "third" ) )
            m_document.SetEnabled( (int) i, false );
    }

    DRC_RULE_VIEW again( &m_board, &m_document );

    BOOST_CHECK( again.FloorChanges( settings ).empty() );
    BOOST_CHECK_EQUAL( settings.m_MinClearance, mm( 0.2 ) );
}


BOOST_AUTO_TEST_CASE( EveryKindWithAPageHasARuleThatSurvivesTheDocument )
{
    // The page a kind opens makes this rule (New Rule does the same); the document keeps it as text, and the view reads
    // the text back as a rule of the kind
    for( const DRC_RULE_KIND& kind : DRC_RULE_KINDS::All() )
    {
        if( kind.m_panelTypes.empty() || kind.IsVariant() )
            continue;

        BOARD             board;
        DRC_RULE_DOCUMENT document( &board );

        DRC_RULE_EDITOR_CONSTRAINT_NAME panel = kind.m_panelTypes.front();

        DRC_RE_BASE_CONSTRAINT_DATA                  base( document.NextId(), wxS( "kind_rule" ) );
        std::shared_ptr<DRC_RE_BASE_CONSTRAINT_DATA> data = DRC_RULE_EDITOR_UTILS::CreateConstraintData( panel, base );

        data->SetConstraintCode( DRC_RULE_EDITOR_UTILS::ConstraintToKicadDrc( panel ) );

        // A page that needs a value before it can write the rule (a via style with no size) holds the rule back with a
        // message until it has one, and a text rule is its text
        if( panel == CUSTOM_RULE || !data->Validate().isValid )
            continue;

        DRC_RE_LOADED_PANEL_ENTRY entry( panel, data, wxS( "kind_rule" ), wxEmptyString, data->GetSeverity(),
                                         LSET( data->GetLayers() ) );

        entry.wasEdited = true;
        BOOST_REQUIRE_MESSAGE( document.Add( entry ) >= 0, kind.GetName() );

        wxString text = document.GetText();

        DRC_RULE_DOCUMENT reloaded( &board );

        reloaded.SetText( text );
        BOOST_REQUIRE_MESSAGE( !reloaded.Entries().empty(), kind.GetName() << ": " << text );

        DRC_RULE_VIEW view( &board, &reloaded );
        bool          isFound = false;

        for( const DRC_RULE_ROW& row : view.Rows() )
        {
            if( row.m_name == wxS( "kind_rule" ) && row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
            {
                isFound = isFound || row.m_kind == kind.m_id;

                // One form for every row
                BOOST_CHECK_MESSAGE( row.m_attributeSummary.IsEmpty() || !row.m_attributeSummary.Contains( wxS( "(" ) ),
                                     kind.GetName() << ": " << row.m_attributeSummary );
            }
        }

        BOOST_CHECK_MESSAGE( isFound, kind.GetName() << " lost its rule: " << text );
    }
}


BOOST_AUTO_TEST_CASE( VariantKindsAreToldApartByTheirScope )
{
    BOARD board;
    board.SetCopperLayerCount( 4 );
    board.SetLayerType( In1_Cu, LT_POWER );

    DRC_RULE_DOCUMENT document( &board );

    document.SetText( wxS( "(version 2)\n"
                           "(rule \"plane_gap\"\n"
                           "\t(layer \"In1.Cu\")\n"
                           "\t(constraint clearance (min 0.4mm)))\n"
                           "(rule \"signal_gap\"\n"
                           "\t(layer \"In2.Cu\")\n"
                           "\t(constraint clearance (min 0.2mm)))\n"
                           "(rule \"silk_to_pad\"\n"
                           "\t(constraint silk_clearance (min 0.15mm))\n"
                           "\t(condition \"(A.Layer == 'F.SilkS' || A.Layer == 'B.SilkS') && B.Type == 'Pad'\"))\n"
                           "(rule \"silk_to_silk\"\n"
                           "\t(constraint silk_clearance (min 0.1mm)))\n" ) );

    DRC_RULE_VIEW view( &board, &document );

    auto namesOf = [&]( DRC_RULE_KIND_ID aKind )
    {
        std::vector<wxString> names;

        for( int index : view.RowsOfKind( aKind ) )
        {
            if( view.Rows()[index].m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
                names.push_back( view.Rows()[index].m_name );
        }

        return names;
    };

    BOOST_CHECK( namesOf( DRC_RULE_KIND_ID::POWER_PLANE_CLEARANCE ) == std::vector<wxString>{ wxS( "plane_gap" ) } );
    BOOST_CHECK( namesOf( DRC_RULE_KIND_ID::CLEARANCE ) == std::vector<wxString>{ wxS( "signal_gap" ) } );
    BOOST_CHECK( namesOf( DRC_RULE_KIND_ID::SILK_TO_SOLDER_MASK_CLEARANCE )
                 == std::vector<wxString>{ wxS( "silk_to_pad" ) } );
    BOOST_CHECK( namesOf( DRC_RULE_KIND_ID::SILK_TO_SILK_CLEARANCE )
                 == std::vector<wxString>{ wxS( "silk_to_silk" ) } );
}


namespace
{
/// The clearance rules' names, best priority first, and the document index of the rule called \a aName
std::vector<wxString> clearanceOrder( const DRC_RULE_VIEW& aView )
{
    std::vector<wxString> names;

    for( int row : aView.RowsOfKind( DRC_RULE_KIND_ID::CLEARANCE ) )
    {
        if( aView.Rows()[row].m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
            names.push_back( aView.Rows()[row].m_name );
    }

    return names;
}


int documentIndexOf( const DRC_RULE_VIEW& aView, const wxString& aName )
{
    for( const DRC_RULE_ROW& row : aView.Rows() )
    {
        if( row.m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE && row.m_name == aName )
            return row.m_documentIndex;
    }

    return -1;
}
} // namespace


// The Design Rules dialog's Priority column, in the model (#852): a rule moved in the document until it has the
// priority it was given, past rules of other kinds, with the rows kept current
BOOST_FIXTURE_TEST_CASE( SetPriorityMovesTheRuleToThePriorityGiven, VIEW_FIXTURE )
{
    using STATUS = DRC_PRIORITY_RESULT::STATUS;

    struct STEP
    {
        const char*           rule;
        int                   priority;
        STATUS                status;
        std::vector<wxString> order; ///< The clearance rules after, best first
    };

    // The file has first, second, third and then hole, so third wins (priority 1) and first is last (3)
    const STEP steps[] = {
        { "third", 1, STATUS::DONE, { wxS( "third" ), wxS( "second" ), wxS( "first" ) } }, // already there
        { "third", 3, STATUS::DONE, { wxS( "second" ), wxS( "first" ), wxS( "third" ) } }, // two steps up the file
        { "third", 1, STATUS::DONE, { wxS( "third" ), wxS( "second" ), wxS( "first" ) } }, // back down
        { "first", 2, STATUS::DONE, { wxS( "third" ), wxS( "first" ), wxS( "second" ) } }, // one step
        { "first", 0, STATUS::OUT_OF_RANGE, { wxS( "third" ), wxS( "first" ), wxS( "second" ) } },
        { "first", 4, STATUS::OUT_OF_RANGE, { wxS( "third" ), wxS( "first" ), wxS( "second" ) } },
        { "first", -1, STATUS::OUT_OF_RANGE, { wxS( "third" ), wxS( "first" ), wxS( "second" ) } },
    };

    DRC_RULE_VIEW view( &m_board, &m_document );

    for( const STEP& step : steps )
    {
        BOOST_TEST_CONTEXT( step.rule << " to " << step.priority )
        {
            const wxString            before = m_document.GetText();
            const int                 index = documentIndexOf( view, wxString::FromUTF8( step.rule ) );
            const DRC_PRIORITY_RESULT result = view.SetPriority( index, DRC_RULE_KIND_ID::CLEARANCE, step.priority );

            BOOST_CHECK( result.m_status == step.status );
            BOOST_CHECK_EQUAL( result.m_ruleCount, 3 );

            const std::vector<wxString> order = clearanceOrder( view );
            BOOST_CHECK_EQUAL_COLLECTIONS( order.begin(), order.end(), step.order.begin(), step.order.end() );

            if( step.status == STATUS::DONE )
                BOOST_CHECK_EQUAL( result.m_documentIndex, documentIndexOf( view, wxString::FromUTF8( step.rule ) ) );
            else
                BOOST_CHECK_EQUAL( m_document.GetText(), before ); // nothing moved
        }
    }

    // The hole rule, of another kind, keeps its place among its own: the only one, priority 1
    for( int row : view.RowsOfKind( DRC_RULE_KIND_ID::HOLE_SIZE ) )
    {
        if( view.Rows()[row].m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE )
            BOOST_CHECK_EQUAL( view.Rows()[row].m_priority, 1 );
    }
}


BOOST_FIXTURE_TEST_CASE( SetPriorityFindsNoRuleOfAnotherKindOrIndex, VIEW_FIXTURE )
{
    using STATUS = DRC_PRIORITY_RESULT::STATUS;

    DRC_RULE_VIEW  view( &m_board, &m_document );
    const wxString before = m_document.GetText();

    // The hole rule is not a clearance rule; an index the document does not have is no rule at all
    BOOST_CHECK( view.SetPriority( documentIndexOf( view, wxS( "hole" ) ), DRC_RULE_KIND_ID::CLEARANCE, 1 ).m_status
                 == STATUS::NOT_FOUND );
    BOOST_CHECK( view.SetPriority( -1, DRC_RULE_KIND_ID::CLEARANCE, 1 ).m_status == STATUS::NOT_FOUND );
    BOOST_CHECK( view.SetPriority( 1000, DRC_RULE_KIND_ID::CLEARANCE, 1 ).m_status == STATUS::NOT_FOUND );

    BOOST_CHECK_EQUAL( m_document.GetText(), before );
}


BOOST_FIXTURE_TEST_CASE( SetPriorityCountsADisabledRuleAsTheDialogShowsIt, VIEW_FIXTURE )
{
    // A disabled rule keeps its row and its priority number, so it takes part in the order as the dialog shows it
    m_document.SetEnabled( documentIndexOf( DRC_RULE_VIEW( &m_board, &m_document ), wxS( "second" ) ), false );

    DRC_RULE_VIEW             view( &m_board, &m_document );
    const DRC_PRIORITY_RESULT result =
            view.SetPriority( documentIndexOf( view, wxS( "first" ) ), DRC_RULE_KIND_ID::CLEARANCE, 1 );

    BOOST_CHECK( result.m_status == DRC_PRIORITY_RESULT::STATUS::DONE );

    const std::vector<wxString> order = clearanceOrder( view );
    const std::vector<wxString> expected = { wxS( "first" ), wxS( "third" ), wxS( "second" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( order.begin(), order.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_SUITE_END()


BOOST_AUTO_TEST_SUITE( DRC_RULE_SCOPE_TESTS )


namespace
{

struct SHAPE
{
    wxString         m_condition;
    wxString         m_firstLayer;
    DRC_SCOPE_CHOICE m_firstChoice;
    wxString         m_firstText;
    DRC_SCOPE_CHOICE m_secondChoice;
    wxString         m_secondText;
};


const std::vector<SHAPE>& shapes()
{
    static const std::vector<SHAPE> table = {
        { wxS( "" ), wxS( "" ), DRC_SCOPE_CHOICE::ALL, wxS( "All" ), DRC_SCOPE_CHOICE::ALL, wxS( "All" ) },
        { wxS( "A.NetName == 'GND'" ), wxS( "" ), DRC_SCOPE_CHOICE::NET, wxS( "InNet('GND')" ), DRC_SCOPE_CHOICE::ALL,
          wxS( "All" ) },
        { wxS( "A.hasNetclass('HV')" ), wxS( "" ), DRC_SCOPE_CHOICE::NET_CLASS, wxS( "InNetClass('HV')" ),
          DRC_SCOPE_CHOICE::ALL, wxS( "All" ) },
        { wxS( "A.NetClass == 'HV'" ), wxS( "" ), DRC_SCOPE_CHOICE::NET_CLASS, wxS( "InNetClass('HV')" ),
          DRC_SCOPE_CHOICE::ALL, wxS( "All" ) },
        { wxS( "" ), wxS( "F.Cu" ), DRC_SCOPE_CHOICE::LAYER, wxS( "OnLayer('F.Cu')" ), DRC_SCOPE_CHOICE::ALL,
          wxS( "All" ) },
        { wxS( "A.NetName == 'GND'" ), wxS( "F.Cu" ), DRC_SCOPE_CHOICE::NET_AND_LAYER,
          wxS( "InNet('GND') And OnLayer('F.Cu')" ), DRC_SCOPE_CHOICE::ALL, wxS( "All" ) },
        { wxS( "B.NetName == 'VCC'" ), wxS( "" ), DRC_SCOPE_CHOICE::ALL, wxS( "All" ), DRC_SCOPE_CHOICE::NET,
          wxS( "InNet('VCC')" ) },
        { wxS( "B.hasNetclass('LV')" ), wxS( "" ), DRC_SCOPE_CHOICE::ALL, wxS( "All" ), DRC_SCOPE_CHOICE::NET_CLASS,
          wxS( "InNetClass('LV')" ) },
        { wxS( "B.existsOnLayer('B.Cu')" ), wxS( "" ), DRC_SCOPE_CHOICE::ALL, wxS( "All" ), DRC_SCOPE_CHOICE::LAYER,
          wxS( "OnLayer('B.Cu')" ) },
        { wxS( "A.NetName == 'GND' && B.NetName == 'VCC' && B.existsOnLayer('B.Cu')" ), wxS( "F.Cu" ),
          DRC_SCOPE_CHOICE::NET_AND_LAYER, wxS( "InNet('GND') And OnLayer('F.Cu')" ), DRC_SCOPE_CHOICE::NET_AND_LAYER,
          wxS( "InNet('VCC') And OnLayer('B.Cu')" ) },
        { wxS( "A.Type == 'Via'" ), wxS( "" ), DRC_SCOPE_CHOICE::CUSTOM_QUERY, wxS( "A.Type == 'Via'" ),
          DRC_SCOPE_CHOICE::ALL, wxS( "All" ) },
        { wxS( "A.NetName == 'GND' && A.Type == 'Via' && B.Type == 'Pad'" ), wxS( "" ), DRC_SCOPE_CHOICE::CUSTOM_QUERY,
          wxS( "A.NetName == 'GND' && A.Type == 'Via'" ), DRC_SCOPE_CHOICE::CUSTOM_QUERY, wxS( "B.Type == 'Pad'" ) },
        { wxS( "A.hasNetclass('HV') && A.NetName == 'GND'" ), wxS( "" ), DRC_SCOPE_CHOICE::CUSTOM_QUERY,
          wxS( "A.NetName == 'GND' && A.hasNetclass('HV')" ), DRC_SCOPE_CHOICE::ALL, wxS( "All" ) },
        // A condition with no A or B in a term is the first object's
        { wxS( "(A.Type == 'Via' || A.Type == 'Pad') && B.NetName == 'x'" ), wxS( "" ), DRC_SCOPE_CHOICE::CUSTOM_QUERY,
          wxS( "(A.Type == 'Via' || A.Type == 'Pad')" ), DRC_SCOPE_CHOICE::NET, wxS( "InNet('x')" ) },
    };

    return table;
}


const std::vector<wxString>& unsplittable()
{
    static const std::vector<wxString> table = {
        wxS( "A.NetClass != B.NetClass" ),
        wxS( "A.NetName == 'a' || A.NetName == 'b'" ),
        wxS( "A.NetName == 'GND' && A.NetClass == B.NetClass" ),
        wxS( "(A.Type == 'Via' && B.Type == 'Pad')" ),
        wxS( "A.NetName == 'GND' &&" ),
    };

    return table;
}

} // namespace


BOOST_AUTO_TEST_CASE( EachRecognizedShapeIsItsScopeChoice )
{
    for( const SHAPE& shape : shapes() )
    {
        BOOST_TEST_CONTEXT( shape.m_condition << " layer " << shape.m_firstLayer )
        {
            DRC_RULE_SCOPES scopes = DRC_RULE_SCOPES::Split( shape.m_condition, shape.m_firstLayer );

            BOOST_CHECK( !scopes.m_isFullQuery );
            BOOST_CHECK( scopes.m_first.Choice() == shape.m_firstChoice );
            BOOST_CHECK_EQUAL( scopes.m_first.Text(), shape.m_firstText );
            BOOST_CHECK( scopes.m_second.Choice() == shape.m_secondChoice );
            BOOST_CHECK_EQUAL( scopes.m_second.Text( true ), shape.m_secondText );
        }
    }
}


BOOST_AUTO_TEST_CASE( EachShapeRoundTripsThroughItsScopeChoice )
{
    for( const SHAPE& shape : shapes() )
    {
        BOOST_TEST_CONTEXT( shape.m_condition << " layer " << shape.m_firstLayer )
        {
            DRC_RULE_SCOPES scopes = DRC_RULE_SCOPES::Split( shape.m_condition, shape.m_firstLayer );
            wxString        composed = DRC_RULE_SCOPES::Compose( scopes );

            BOOST_CHECK( DRC_RULE_SCOPES::Split( composed, shape.m_firstLayer ) == scopes );

            // Unedited, the condition is returned as it was written, byte for byte
            BOOST_CHECK_EQUAL( DRC_RULE_SCOPES::Join( scopes, shape.m_condition, shape.m_firstLayer ),
                               shape.m_condition );
        }
    }
}


BOOST_AUTO_TEST_CASE( AnUnsplittableConditionIsAFullQueryAndComesBackUnchanged )
{
    for( const wxString& condition : unsplittable() )
    {
        BOOST_TEST_CONTEXT( condition )
        {
            DRC_RULE_SCOPES scopes = DRC_RULE_SCOPES::Split( condition, wxS( "F.Cu" ) );

            BOOST_CHECK( scopes.m_isFullQuery );
            BOOST_CHECK_EQUAL( scopes.m_fullQuery, condition );
            BOOST_CHECK( scopes.m_first.IsAll() );
            BOOST_CHECK( scopes.m_second.IsAll() );
            BOOST_CHECK_EQUAL( DRC_RULE_SCOPES::Join( scopes, condition, wxS( "F.Cu" ) ), condition );
            BOOST_CHECK_EQUAL( DRC_RULE_SCOPES::Compose( scopes ), condition );
        }
    }
}


BOOST_AUTO_TEST_CASE( UneditedConditionsKeepTheirSpellingAndEditedOnesAreComposed )
{
    const wxString odd = wxS( "  A.NetName=='GND'   &&\n\tB.hasNetclass( \"LV\" )  " );

    DRC_RULE_SCOPES scopes = DRC_RULE_SCOPES::Split( odd );

    BOOST_CHECK( scopes.m_first.Choice() == DRC_SCOPE_CHOICE::NET );
    BOOST_CHECK( scopes.m_second.Choice() == DRC_SCOPE_CHOICE::NET_CLASS );
    BOOST_CHECK_EQUAL( DRC_RULE_SCOPES::Join( scopes, odd ), odd );

    scopes.m_first.m_netName = wxS( "VCC" );
    BOOST_CHECK_EQUAL( DRC_RULE_SCOPES::Join( scopes, odd ), wxS( "A.NetName == 'VCC' && B.hasNetclass('LV')" ) );

    // A scope built from nothing writes the shapes of the table
    DRC_RULE_SCOPES built;
    built.m_first.m_netClass = wxS( "HV" );
    built.m_second.m_layer = wxS( "B.Cu" );
    built.m_second.m_customTerms.push_back( wxS( "B.Type == 'Pad'" ) );

    BOOST_CHECK_EQUAL( DRC_RULE_SCOPES::Compose( built ),
                       wxS( "A.hasNetclass('HV') && B.existsOnLayer('B.Cu') && B.Type == 'Pad'" ) );
}


namespace
{

/// The condition of every rule in a rules file, or nothing when the file does not parse
std::vector<wxString> conditionsOf( const wxString& aPath )
{
    std::vector<wxString> conditions;
    wxFFile               file( aPath, wxS( "rb" ) );
    wxString              text;

    if( !file.IsOpened() || !file.ReadAll( &text, wxConvUTF8 ) )
        return conditions;

    std::vector<std::shared_ptr<DRC_RULE>> rules;

    try
    {
        DRC_RULES_PARSER parser( text, aPath );
        parser.Parse( rules, nullptr );
    }
    catch( const IO_ERROR& )
    {
        return conditions;
    }

    for( const std::shared_ptr<DRC_RULE>& rule : rules )
    {
        if( rule->m_Condition )
            conditions.push_back( rule->m_Condition->GetExpression() );
    }

    return conditions;
}


void collectRuleFiles( const wxString& aDirectory, std::vector<wxString>& aFiles )
{
    wxDir directory( aDirectory );

    if( !directory.IsOpened() )
        return;

    wxString name;

    for( bool more = directory.GetFirst( &name ); more; more = directory.GetNext( &name ) )
    {
        wxString path = aDirectory + wxFileName::GetPathSeparator() + name;

        if( wxDirExists( path ) )
            collectRuleFiles( path, aFiles );
        else if( name.EndsWith( wxS( ".kicad_dru" ) ) )
            aFiles.push_back( path );
    }
}

} // namespace


BOOST_AUTO_TEST_CASE( SplitThenJoinReturnsEveryConditionOfTheRuleFilesByteForByte )
{
    const std::filesystem::path root = std::filesystem::path( KI_TEST::GetPcbnewTestDataDir() ) / ".." / ".." / "..";

    std::vector<wxString> files;
    collectRuleFiles( wxString( ( root / "demos" ).lexically_normal().string() ), files );
    collectRuleFiles( wxString( KI_TEST::GetPcbnewTestDataDir() ), files );

    BOOST_REQUIRE_MESSAGE( !files.empty(), "No .kicad_dru files were found beside the test data" );

    int conditions = 0;
    int fullQueries = 0;

    for( const wxString& file : files )
    {
        for( const wxString& condition : conditionsOf( file ) )
        {
            BOOST_TEST_CONTEXT( file << ": " << condition )
            {
                for( const wxString& layer : { wxString(), wxString( wxS( "F.Cu" ) ) } )
                {
                    DRC_RULE_SCOPES scopes = DRC_RULE_SCOPES::Split( condition, layer );

                    BOOST_CHECK_EQUAL( DRC_RULE_SCOPES::Join( scopes, condition, layer ), condition );

                    // Spelled canonically, it still means what it meant
                    BOOST_CHECK( DRC_RULE_SCOPES::Split( DRC_RULE_SCOPES::Compose( scopes ), layer ) == scopes );
                    fullQueries += scopes.m_isFullQuery ? 1 : 0;
                }

                ++conditions;
            }
        }
    }

    BOOST_TEST_MESSAGE( conditions << " conditions in " << files.size() << " rule files, " << fullQueries / 2
                                   << " of them Full Queries" );
    BOOST_CHECK_GT( conditions, 20 );
}


BOOST_AUTO_TEST_SUITE_END()

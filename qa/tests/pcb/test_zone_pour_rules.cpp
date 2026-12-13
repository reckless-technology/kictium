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

/**
 * @file test_zone_pour_rules.cpp
 *
 * The Polygon Pour Manager's New Clearance Rule, New Connect Style and Polygon Class (#298). A rule is made for a
 * pour or its class through the Rule Wizard's path, read back by the rules parser and the rule editor, and must change
 * the fill of the pours it names and of no other.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_file_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <zone.h>
#include <zone_manager/zone_pour_rules.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>


namespace
{

using POLYGON_POURS::RULE_SCOPE;


int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// A 20 mm square board with GND and SIG, a pour of GND on each outer layer, and a rules document of its own
struct POUR_RULES_BOARD
{
    std::unique_ptr<BOARD> m_board = std::make_unique<BOARD>();
    NETINFO_ITEM*          m_gnd = nullptr;
    NETINFO_ITEM*          m_signal = nullptr;
    ZONE*                  m_top = nullptr;
    ZONE*                  m_bottom = nullptr;
    std::filesystem::path  m_directory = std::filesystem::temp_directory_path() / "kictium_pour_rules";

    POUR_RULES_BOARD()
    {
        PCB_SHAPE* edge = new PCB_SHAPE( m_board.get(), SHAPE_T::RECTANGLE );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( VECTOR2I( 0, 0 ) );
        edge->SetEnd( VECTOR2I( mm( 20 ), mm( 20 ) ) );
        m_board->Add( edge );

        m_gnd = new NETINFO_ITEM( m_board.get(), wxS( "GND" ), 1 );
        m_board->Add( m_gnd );
        m_signal = new NETINFO_ITEM( m_board.get(), wxS( "SIG" ), 2 );
        m_board->Add( m_signal );

        m_top = addPour( F_Cu, wxS( "GND Top" ) );
        m_bottom = addPour( B_Cu, wxS( "GND Bottom" ) );

        std::filesystem::remove_all( m_directory );
        std::filesystem::create_directories( m_directory );
    }

    ~POUR_RULES_BOARD() { std::filesystem::remove_all( m_directory ); }

    ZONE* addPour( PCB_LAYER_ID aLayer, const wxString& aName )
    {
        ZONE* zone = new ZONE( m_board.get() );
        zone->SetLayer( aLayer );
        zone->SetNet( m_gnd );
        zone->SetZoneName( aName );
        zone->SetIslandRemovalMode( ISLAND_REMOVAL_MODE::NEVER );
        zone->SetLocalClearance( mm( 0.2 ) ); // a new zone's own is 0.5 mm
        zone->AppendCorner( VECTOR2I( mm( 2 ), mm( 2 ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( 18 ), mm( 2 ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( 18 ), mm( 18 ) ), -1 );
        zone->AppendCorner( VECTOR2I( mm( 2 ), mm( 18 ) ), -1 );
        m_board->Add( zone );
        return zone;
    }

    /// The rules text, saved as a project's .kicad_dru is and compiled by the engine the filler asks
    void fill( const wxString& aRules )
    {
        const std::filesystem::path rulesPath = m_directory / "board.kicad_dru";
        wxFFile                     file( wxString( rulesPath.string() ), wxS( "w" ) );

        BOOST_REQUIRE( file.IsOpened() );
        BOOST_REQUIRE( file.Write( aRules ) );
        file.Close();

        BOARD_DESIGN_SETTINGS& settings = m_board->GetDesignSettings();
        auto                   engine = std::make_shared<DRC_ENGINE>( m_board.get(), &settings );

        BOOST_REQUIRE_NO_THROW( engine->InitEngine( wxFileName( wxString( rulesPath.string() ) ) ) );
        settings.m_DRCEngine = engine;

        for( ZONE* zone : m_board->Zones() )
            zone->UnFill();

        m_board->BuildConnectivity();
        KI_TEST::FillZones( m_board.get() );
    }
};


bool isPoured( const ZONE* aZone, PCB_LAYER_ID aLayer, double aX, double aY )
{
    std::shared_ptr<SHAPE_POLY_SET> fill = aZone->GetFilledPolysList( aLayer );

    return fill && fill->Contains( VECTOR2I( mm( aX ), mm( aY ) ) );
}


/// The rule editor's row for the rule called \a aName, read back from \a aText; null when it has none
std::optional<DRC_RULE_ROW> rowNamed( const wxString& aText, const wxString& aName )
{
    BOARD             board;
    DRC_RULE_DOCUMENT document( &board );

    document.SetText( aText );

    DRC_RULE_VIEW view( &board, &document );

    for( const DRC_RULE_ROW& row : view.Rows() )
    {
        if( row.m_name == aName )
            return row;
    }

    return std::nullopt;
}

} // namespace


BOOST_AUTO_TEST_SUITE( PourRules )


// A rule names a pour by its name or its class, both as zones, and cannot name one whose name the rules language
// cannot write inside a string
BOOST_AUTO_TEST_CASE( TheConditionNamesThePourOrItsClass )
{
    BOARD board;
    ZONE  pour( &board );

    BOOST_CHECK( POLYGON_POURS::PourRuleCondition( pour, RULE_SCOPE::THIS_POUR ).IsEmpty() );
    BOOST_CHECK( POLYGON_POURS::PourRuleCondition( pour, RULE_SCOPE::POUR_CLASS ).IsEmpty() );

    pour.SetZoneName( wxS( "GND Top" ) );
    pour.SetPourClass( wxS( "Analog" ) );

    BOOST_CHECK_EQUAL( POLYGON_POURS::PourRuleCondition( pour, RULE_SCOPE::THIS_POUR ),
                       wxS( "A.Type == 'Zone' && A.Name == 'GND Top'" ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::PourRuleCondition( pour, RULE_SCOPE::POUR_CLASS ),
                       wxS( "A.Type == 'Zone' && A.customProperty('kictium_pour_class') == 'Analog'" ) );

    pour.SetZoneName( wxS( "Relay's pour" ) );
    BOOST_CHECK( POLYGON_POURS::PourRuleCondition( pour, RULE_SCOPE::THIS_POUR ).IsEmpty() );

    // The class is the pour's own, saved as a custom property the properties panel does not list
    BOOST_CHECK_EQUAL( pour.GetPourClass(), wxS( "Analog" ) );

    for( const PROPERTY_BASE* property : pour.GetDynamicProperties() )
        BOOST_CHECK( !property->Name().Lower().StartsWith( wxS( "kictium_" ) ) );

    pour.SetPourClass( wxEmptyString );
    BOOST_CHECK( pour.GetPourClass().IsEmpty() );
}


// New Clearance Rule for GND Top: a SIG track crosses both pours at y = 10 mm, 0.25 mm wide. Without the rule each
// pour keeps 0.2 mm from its edge; with a 1 mm rule for GND Top, that pour keeps 1 mm and GND Bottom still 0.2 mm.
BOOST_AUTO_TEST_CASE( AClearanceRuleForAPourIsReadBackAndKeepsThatPourAway )
{
    POUR_RULES_BOARD board;

    for( PCB_LAYER_ID layer : { F_Cu, B_Cu } )
    {
        PCB_TRACK* track = new PCB_TRACK( board.m_board.get() );
        track->SetLayer( layer );
        track->SetNet( board.m_signal );
        track->SetWidth( mm( 0.25 ) );
        track->SetStart( VECTOR2I( mm( 4 ), mm( 10 ) ) );
        track->SetEnd( VECTOR2I( mm( 16 ), mm( 10 ) ) );
        board.m_board->Add( track );
    }

    DRC_RULE_DOCUMENT document( board.m_board.get() );
    DRC_RULE_VIEW     view( board.m_board.get(), &document );

    board.fill( wxS( "(version 1)\n" ) );
    BOOST_CHECK( isPoured( board.m_top, F_Cu, 10, 10.6 ) );
    BOOST_CHECK( isPoured( board.m_bottom, B_Cu, 10, 10.6 ) );

    BOOST_REQUIRE_GE(
            POLYGON_POURS::AddPourClearanceRule( document, view, *board.m_top, RULE_SCOPE::THIS_POUR, mm( 1 ) ), 0 );

    const wxString text = document.GetText();

    BOOST_TEST_MESSAGE( text );
    BOOST_CHECK( text.Contains( wxS( "Pour_GND_Top_Clearance" ) ) );
    BOOST_CHECK( text.Contains( wxS( "A.Type == 'Zone' && A.Name == 'GND Top'" ) ) );

    // The rule editor reads it as a Clearance rule of 1 mm
    std::optional<DRC_RULE_ROW> row = rowNamed( text, wxS( "Pour_GND_Top_Clearance" ) );

    BOOST_REQUIRE( row.has_value() );
    BOOST_CHECK( row->m_kind == DRC_RULE_KIND_ID::CLEARANCE );
    BOOST_CHECK_EQUAL( row->m_attributeSummary, wxS( "Clearance = 1mm" ) );

    // The engine compiles it, and the filler keeps GND Top, and only GND Top, 1 mm from the track
    board.fill( text );
    BOOST_CHECK( !isPoured( board.m_top, F_Cu, 10, 10.6 ) );
    BOOST_CHECK( !isPoured( board.m_top, F_Cu, 10, 11.0 ) );
    BOOST_CHECK( isPoured( board.m_top, F_Cu, 10, 11.4 ) );
    BOOST_CHECK( isPoured( board.m_bottom, B_Cu, 10, 10.6 ) );
}


// New Connect Style for the class Analog: a GND pad 1 mm round sits at (10, 10) through both pours. By default it
// joins each by thermal relief, leaving a 0.5 mm gap between the spokes; with Solid for the class, GND Top, of the
// class, pours right up to the pad and GND Bottom, of none, keeps its relief.
BOOST_AUTO_TEST_CASE( AConnectStyleRuleForAClassChangesThePoursOfTheClass )
{
    POUR_RULES_BOARD board;

    FOOTPRINT* footprint = new FOOTPRINT( board.m_board.get() );
    PAD*       pad = new PAD( footprint );
    pad->SetAttribute( PAD_ATTRIB::PTH );
    pad->SetLayerSet( PAD::PTHMask() );
    pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
    pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( 1 ), mm( 1 ) ) );
    pad->SetDrillSize( VECTOR2I( mm( 0.5 ), mm( 0.5 ) ) );
    pad->SetNumber( wxS( "1" ) );
    pad->SetNet( board.m_gnd );
    footprint->Add( pad );
    footprint->SetPosition( VECTOR2I( mm( 10 ), mm( 10 ) ) );
    board.m_board->Add( footprint );

    board.m_top->SetPourClass( wxS( "Analog" ) );

    // 0.9 mm from the pad's middle, in the relief gap, and clear of spokes on the axes and the diagonals
    const double angle = M_PI / 8;
    const double x = 10 + 0.9 * std::cos( angle );
    const double y = 10 + 0.9 * std::sin( angle );

    DRC_RULE_DOCUMENT document( board.m_board.get() );
    DRC_RULE_VIEW     view( board.m_board.get(), &document );

    board.fill( wxS( "(version 1)\n" ) );
    BOOST_CHECK( !isPoured( board.m_top, F_Cu, x, y ) );
    BOOST_CHECK( !isPoured( board.m_bottom, B_Cu, x, y ) );

    BOOST_REQUIRE_GE( POLYGON_POURS::AddPourConnectStyleRule( document, view, *board.m_top, RULE_SCOPE::POUR_CLASS,
                                                              wxS( "solid" ) ),
                      0 );

    const wxString text = document.GetText();

    BOOST_TEST_MESSAGE( text );
    BOOST_CHECK( text.Contains( wxS( "PourClass_Analog_ConnectStyle" ) ) );
    BOOST_CHECK( text.Contains( wxS( "A.customProperty('kictium_pour_class') == 'Analog'" ) ) );

    std::optional<DRC_RULE_ROW> row = rowNamed( text, wxS( "PourClass_Analog_ConnectStyle" ) );

    BOOST_REQUIRE( row.has_value() );
    BOOST_CHECK( row->m_kind == DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE );

    board.fill( text );
    BOOST_CHECK( isPoured( board.m_top, F_Cu, x, y ) );
    BOOST_CHECK( !isPoured( board.m_bottom, B_Cu, x, y ) );
}


// A pour's class is saved in the board file as a custom property, which a reader that does not know it keeps
BOOST_AUTO_TEST_CASE( APoursClassIsSavedInTheBoardFile )
{
    POUR_RULES_BOARD board;

    board.m_top->SetPourClass( wxS( "Analog" ) );

    const std::filesystem::path boardPath = board.m_directory / "pour_class.kicad_pcb";

    KI_TEST::DumpBoardToFile( *board.m_board, boardPath );

    std::unique_ptr<BOARD> reloaded = KI_TEST::ReadBoardFromFileOrStream( boardPath.string() );

    BOOST_REQUIRE( reloaded );

    for( ZONE* zone : reloaded->Zones() )
    {
        if( zone->GetZoneName() == wxS( "GND Top" ) )
            BOOST_CHECK_EQUAL( zone->GetPourClass(), wxS( "Analog" ) );
        else
            BOOST_CHECK( zone->GetPourClass().IsEmpty() );
    }
}


// A second rule for the same pour takes a name of its own
BOOST_AUTO_TEST_CASE( ASecondRuleForAPourIsNamedApart )
{
    POUR_RULES_BOARD  board;
    DRC_RULE_DOCUMENT document( board.m_board.get() );
    DRC_RULE_VIEW     view( board.m_board.get(), &document );

    POLYGON_POURS::AddPourClearanceRule( document, view, *board.m_top, RULE_SCOPE::THIS_POUR, mm( 1 ) );

    BOOST_CHECK_NE( POLYGON_POURS::PourRuleName( document, *board.m_top, RULE_SCOPE::THIS_POUR, wxS( "Clearance" ) ),
                    wxS( "Pour_GND_Top_Clearance" ) );
    BOOST_CHECK_EQUAL(
            POLYGON_POURS::AddPourClearanceRule( document, view, *board.m_bottom, RULE_SCOPE::POUR_CLASS, mm( 1 ) ),
            -1 );
}


BOOST_AUTO_TEST_SUITE_END()

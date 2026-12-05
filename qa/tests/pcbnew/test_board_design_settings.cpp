/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <board_design_settings_defaults.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <project/net_settings.h>
#include <settings/json_settings.h>
#include <settings/json_settings_internals.h>
#include <settings/settings_manager.h>
#include <pcbnew_utils/board_file_utils.h>
#include <pcbnew_utils/board_test_utils.h>

#include <json_common.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>


namespace
{
struct BDS_TEST_FIXTURE
{
    BDS_TEST_FIXTURE() :
            m_board( new BOARD() )
    { }

    std::filesystem::path LoadCtrlBoard( const std::filesystem::path&                aDir,
                                         const std::function<void( nlohmann::json& )>& aEdit )
    {
        namespace fs = std::filesystem;

        fs::path       proPath = aDir / "ctrl-board.kicad_pro";
        fs::path       sourcePath = fs::path( KI_TEST::GetTestDataRootDir() ) / "common" / "git" / "mdw_ctrl_board";
        std::ifstream  source( sourcePath / "ctrl-board.kicad_pro" );
        nlohmann::json doc = nlohmann::json::parse( source );

        aEdit( doc );
        std::ofstream( proPath ) << doc.dump( 2 );

        BOOST_REQUIRE( m_settingsManager.LoadProject( wxString::FromUTF8( proPath.string() ) ) );
        return proPath;
    }

    nlohmann::json SaveCtrlBoard( const std::function<void( nlohmann::json& )>& aEdit )
    {
        KI_TEST::SCOPED_TEMP_DIR dir( "kicad_qa_bds_ctrl_board" );
        std::filesystem::path    proPath = LoadCtrlBoard( dir.Path(), aEdit );

        m_board->SetProject( &m_settingsManager.Prj() );

        m_board->GetDesignSettings().m_MinClearance += pcbIUScale.mmToIU( 0.05 );
        BOOST_REQUIRE( m_settingsManager.SaveProject() );

        m_board->ClearProject();
        m_settingsManager.UnloadProject( &m_settingsManager.Prj(), false );

        std::ifstream savedFile( proPath );
        return nlohmann::json::parse( savedFile );
    }

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
};


// A caller-owned parent so a BOARD_DESIGN_SETTINGS can nest under it without a full project.
class BDS_TEST_PARENT : public JSON_SETTINGS
{
public:
    BDS_TEST_PARENT() :
            JSON_SETTINGS( "bds_test_parent", SETTINGS_LOC::NONE, 0, false, false, false )
    {
    }
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( BoardDesignSettings, BDS_TEST_FIXTURE )


/**
 * Regression test for https://gitlab.com/kicad/code/kicad/-/issues/23327
 *
 * Negative silk clearance values must survive a save/load round-trip through
 * the project settings JSON. Previously the PARAM_SCALED lower bound was 0,
 * causing negative values to be reset to the default on load.
 */
BOOST_AUTO_TEST_CASE( NegativeSilkClearanceRoundTrip )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    int negativeValue = pcbIUScale.mmToIU( -0.1 );
    bds.m_SilkClearance = negativeValue;

    // Store all params into the JSON backing store
    bds.Store();

    // Reset to default
    bds.m_SilkClearance = 0;

    // Load back from JSON
    bds.Load();

    BOOST_CHECK_EQUAL( bds.m_SilkClearance, negativeValue );
}


/**
 * Regression test: physical_hole_clearance must count toward the worst-case clearance.
 *
 * GetBiggestClearanceValue() seeds the interactive router's broad-phase search radius.
 * It previously omitted PHYSICAL_HOLE_CLEARANCE_CONSTRAINT, so a physical_hole_clearance
 * rule did not widen that radius. The router then discovered the hole only once a track
 * was already well inside the rule distance, reacting far too late. The worst-case value
 * must be at least the rule's minimum.
 */
BOOST_AUTO_TEST_CASE( BiggestClearanceIncludesPhysicalHoleClearance )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    // Larger than any default clearance, so it can only come from the rule below.
    const int ruleClearance = pcbIUScale.mmToIU( 4.0 );

    auto rule = std::make_shared<DRC_RULE>( wxT( "NPTH Hole to Track Clearance" ) );

    DRC_CONSTRAINT constraint( PHYSICAL_HOLE_CLEARANCE_CONSTRAINT );
    constraint.Value().SetMin( ruleClearance );
    rule->AddConstraint( constraint );

    auto engine = std::make_shared<DRC_ENGINE>( m_board.get(), &bds );
    engine->InitEngine( rule );
    bds.m_DRCEngine = engine;

    BOOST_CHECK_GE( bds.GetBiggestClearanceValue(), ruleClearance );
}


// Regression test for https://gitlab.com/kicad/code/kicad/-/issues/24646
// Cycling predefined sizes must skip the index-0 netclass placeholder on roll-over and stay
// monotonic.
BOOST_AUTO_TEST_CASE( PredefinedTrackWidthCyclingMonotonic )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    // Index 0 is the netclass placeholder; indices 1..5 are sorted predefined sizes.
    bds.m_TrackWidthList = { 0,
                             pcbIUScale.mmToIU( 0.5 ),
                             pcbIUScale.mmToIU( 0.6 ),
                             pcbIUScale.mmToIU( 0.8 ),
                             pcbIUScale.mmToIU( 1.0 ),
                             pcbIUScale.mmToIU( 1.2 ) };

    const int lastReal = (int) bds.m_TrackWidthList.size() - 1;

    // Increment: netclass(0) -> smallest(1) -> ... -> largest, then roll over to smallest, never 0.
    BOOST_CHECK_EQUAL( bds.GetNextTrackWidthIndex( 0, true ), 1 );

    int idx = 1;

    for( int step = 2; step <= lastReal; ++step )
    {
        idx = bds.GetNextTrackWidthIndex( idx, true );
        BOOST_CHECK_EQUAL( idx, step );
    }

    // Roll-over from the largest must skip the placeholder and land on the smallest real size.
    BOOST_CHECK_EQUAL( bds.GetNextTrackWidthIndex( lastReal, true ), 1 );

    // Decrement: smallest(1) rolls over to the largest, never to the placeholder.
    BOOST_CHECK_EQUAL( bds.GetNextTrackWidthIndex( 1, false ), lastReal );

    idx = lastReal;

    for( int step = lastReal - 1; step >= 1; --step )
    {
        idx = bds.GetNextTrackWidthIndex( idx, false );
        BOOST_CHECK_EQUAL( idx, step );
    }

    // A full forward cycle must never report the netclass placeholder once stepping has started.
    idx = bds.GetNextTrackWidthIndex( 0, true );

    for( int step = 0; step < lastReal * 3; ++step )
    {
        BOOST_CHECK_GE( idx, 1 );
        idx = bds.GetNextTrackWidthIndex( idx, true );
    }

    // An empty list (no placeholder, no predefined sizes) must stay at index 0 and never store a
    // negative index through SetTrackWidthIndex.
    bds.m_TrackWidthList.clear();
    BOOST_CHECK_EQUAL( bds.GetNextTrackWidthIndex( 0, true ), 0 );
    BOOST_CHECK_EQUAL( bds.GetNextTrackWidthIndex( 0, false ), 0 );
    bds.SetTrackWidthIndex( bds.GetNextTrackWidthIndex( 0, false ) );
    BOOST_CHECK_EQUAL( bds.GetTrackWidthIndex(), 0 );
}


BOOST_AUTO_TEST_CASE( PredefinedViaSizeCyclingMonotonic )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    // Index 0 is the netclass placeholder; indices 1..3 are sorted predefined via sizes.
    bds.m_ViasDimensionsList = { { 0, 0 },
                                 { pcbIUScale.mmToIU( 0.6 ), pcbIUScale.mmToIU( 0.3 ) },
                                 { pcbIUScale.mmToIU( 0.8 ), pcbIUScale.mmToIU( 0.4 ) },
                                 { pcbIUScale.mmToIU( 1.0 ), pcbIUScale.mmToIU( 0.5 ) } };

    const int lastReal = (int) bds.m_ViasDimensionsList.size() - 1;

    BOOST_CHECK_EQUAL( bds.GetNextViaSizeIndex( 0, true ), 1 );
    BOOST_CHECK_EQUAL( bds.GetNextViaSizeIndex( lastReal, true ), 1 );
    BOOST_CHECK_EQUAL( bds.GetNextViaSizeIndex( 1, false ), lastReal );

    // A list holding only the netclass placeholder must stay put in both directions.
    bds.m_ViasDimensionsList = { { 0, 0 } };
    BOOST_CHECK_EQUAL( bds.GetNextViaSizeIndex( 0, true ), 0 );
    BOOST_CHECK_EQUAL( bds.GetNextViaSizeIndex( 0, false ), 0 );

    // An empty list must stay at index 0 and never store a negative index.
    bds.m_ViasDimensionsList.clear();
    BOOST_CHECK_EQUAL( bds.GetNextViaSizeIndex( 0, true ), 0 );
    BOOST_CHECK_EQUAL( bds.GetNextViaSizeIndex( 0, false ), 0 );
    bds.SetViaSizeIndex( bds.GetNextViaSizeIndex( 0, false ) );
    BOOST_CHECK_EQUAL( bds.GetViaSizeIndex(), 0 );
}


BOOST_AUTO_TEST_CASE( PredefinedDiffPairCyclingMonotonic )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    // Index 0 is the netclass placeholder; indices 1..3 are sorted predefined diff-pair dimensions.
    bds.m_DiffPairDimensionsList = { { 0, 0, 0 },
                                     { pcbIUScale.mmToIU( 0.2 ), pcbIUScale.mmToIU( 0.2 ), 0 },
                                     { pcbIUScale.mmToIU( 0.25 ), pcbIUScale.mmToIU( 0.25 ), 0 },
                                     { pcbIUScale.mmToIU( 0.3 ), pcbIUScale.mmToIU( 0.3 ), 0 } };

    const int lastReal = (int) bds.m_DiffPairDimensionsList.size() - 1;

    BOOST_CHECK_EQUAL( bds.GetNextDiffPairIndex( 0, true ), 1 );
    BOOST_CHECK_EQUAL( bds.GetNextDiffPairIndex( lastReal, true ), 1 );
    BOOST_CHECK_EQUAL( bds.GetNextDiffPairIndex( 1, false ), lastReal );

    // An empty list must stay at index 0 and never store a negative index.
    bds.m_DiffPairDimensionsList.clear();
    BOOST_CHECK_EQUAL( bds.GetNextDiffPairIndex( 0, true ), 0 );
    BOOST_CHECK_EQUAL( bds.GetNextDiffPairIndex( 0, false ), 0 );
    bds.SetDiffPairIndex( bds.GetNextDiffPairIndex( 0, false ) );
    BOOST_CHECK_EQUAL( bds.GetDiffPairIndex(), 0 );
}


// Altium's Shift+B steps the differential pair's width and gap together, through the list and round to the netclass
BOOST_AUTO_TEST_CASE( DiffPairWidthAndGapStepTogetherThroughTheList )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    bds.m_DiffPairDimensionsList = { { 0, 0, 0 },
                                     { pcbIUScale.mmToIU( 0.2 ), pcbIUScale.mmToIU( 0.15 ), 0 },
                                     { pcbIUScale.mmToIU( 0.3 ), pcbIUScale.mmToIU( 0.25 ), 0 } };

    bds.SetDiffPairIndex( 0 );
    bds.CycleDiffPairDimensions();
    BOOST_CHECK_EQUAL( bds.GetDiffPairIndex(), 1 );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairWidth(), pcbIUScale.mmToIU( 0.2 ) );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairGap(), pcbIUScale.mmToIU( 0.15 ) );

    bds.CycleDiffPairDimensions();
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairWidth(), pcbIUScale.mmToIU( 0.3 ) );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairGap(), pcbIUScale.mmToIU( 0.25 ) );

    // Round again, skipping the netclass placeholder as the stock key does
    bds.CycleDiffPairDimensions();
    BOOST_CHECK_EQUAL( bds.GetDiffPairIndex(), 1 );
    BOOST_CHECK( !bds.UseCustomDiffPairDimensions() );

    // A custom size is left for the list
    bds.UseCustomDiffPairDimensions( true );
    bds.CycleDiffPairDimensions();
    BOOST_CHECK( !bds.UseCustomDiffPairDimensions() );
}


// Altium's Shift+6 steps the gap alone: the netclass gap, then each other gap of the list, with the width kept
BOOST_AUTO_TEST_CASE( DiffPairGapStepsAloneThroughTheGapsOnOffer )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();
    const int              ruleWidth = pcbIUScale.mmToIU( 0.2 );
    const int              ruleGap = pcbIUScale.mmToIU( 0.18 );

    bds.m_NetSettings->GetDefaultNetclass()->SetDiffPairWidth( ruleWidth );
    bds.m_NetSettings->GetDefaultNetclass()->SetDiffPairGap( ruleGap );
    bds.m_DiffPairDimensionsList = { { 0, 0, 0 },
                                     { pcbIUScale.mmToIU( 0.3 ), pcbIUScale.mmToIU( 0.15 ), 0 },
                                     { pcbIUScale.mmToIU( 0.3 ), pcbIUScale.mmToIU( 0.25 ), 0 },
                                     { pcbIUScale.mmToIU( 0.4 ), pcbIUScale.mmToIU( 0.15 ), 0 } };
    bds.SetDiffPairIndex( 0 );

    // The gaps are 0.18 (the netclass), 0.15 and 0.25: the repeated 0.15 is offered once
    BOOST_REQUIRE( bds.CycleDiffPairGap() );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairGap(), pcbIUScale.mmToIU( 0.15 ) );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairWidth(), ruleWidth );
    BOOST_CHECK( bds.UseCustomDiffPairDimensions() );

    BOOST_REQUIRE( bds.CycleDiffPairGap() );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairGap(), pcbIUScale.mmToIU( 0.25 ) );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairWidth(), ruleWidth );

    // Round to the netclass gap with the netclass width is the netclass again, not a custom size
    BOOST_REQUIRE( bds.CycleDiffPairGap() );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairGap(), ruleGap );
    BOOST_CHECK( !bds.UseCustomDiffPairDimensions() );
    BOOST_CHECK_EQUAL( bds.GetDiffPairIndex(), 0 );

    // The width of a list entry is kept while the gap steps
    bds.SetDiffPairIndex( 3 );
    BOOST_REQUIRE( bds.CycleDiffPairGap() );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairWidth(), pcbIUScale.mmToIU( 0.4 ) );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairGap(), pcbIUScale.mmToIU( 0.25 ) );

    // Back at the netclass gap with a width that is not the netclass's stays a custom size
    BOOST_REQUIRE( bds.CycleDiffPairGap() );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairGap(), ruleGap );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairWidth(), pcbIUScale.mmToIU( 0.4 ) );
    BOOST_CHECK( bds.UseCustomDiffPairDimensions() );

    // With nothing else on offer there is nothing to step to, and nothing moves
    bds.m_DiffPairDimensionsList = { { 0, 0, 0 } };
    bds.SetDiffPairIndex( 0 );
    BOOST_CHECK( !bds.CycleDiffPairGap() );
    BOOST_CHECK_EQUAL( bds.GetCurrentDiffPairGap(), ruleGap );
}


// Regression test for https://gitlab.com/kicad/code/kicad/-/issues/24644
// Switching track width from the connected-width placeholder must advance to a real size on the
// first press. The router gating is GUI bound, so this drives the same GetNextTrackWidthIndex
// stepping the hotkeys call.
BOOST_AUTO_TEST_CASE( TrackWidthSwitchAdvancesFromConnectedWidth )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    const int size1 = pcbIUScale.mmToIU( 0.25 );
    const int size2 = pcbIUScale.mmToIU( 0.50 );
    const int size3 = pcbIUScale.mmToIU( 1.00 );

    // Index 0 is the netclass/connected-width placeholder; the rest are real predefined sizes.
    bds.m_TrackWidthList = { 0, size1, size2, size3 };
    bds.UseCustomTrackViaSize( false );

    // Start on the connected-width placeholder, as the router does before any override.
    bds.SetTrackWidthIndex( 0 );
    BOOST_CHECK_EQUAL( bds.GetTrackWidthIndex(), 0 );

    auto incIndex = [&]() { bds.SetTrackWidthIndex( bds.GetNextTrackWidthIndex( bds.GetTrackWidthIndex(), true ) ); };
    auto decIndex = [&]() { bds.SetTrackWidthIndex( bds.GetNextTrackWidthIndex( bds.GetTrackWidthIndex(), false ) ); };

    // First "Next" press must move to the first real predefined size, not no-op.
    incIndex();
    BOOST_CHECK_EQUAL( bds.GetTrackWidthIndex(), 1 );
    BOOST_CHECK_EQUAL( bds.GetCurrentTrackWidth(), size1 );

    // Subsequent presses step through the list, then roll over to the smallest real size, skipping
    // the netclass placeholder at index 0.
    incIndex();
    BOOST_CHECK_EQUAL( bds.GetCurrentTrackWidth(), size2 );
    incIndex();
    BOOST_CHECK_EQUAL( bds.GetCurrentTrackWidth(), size3 );
    incIndex();
    BOOST_CHECK_EQUAL( bds.GetTrackWidthIndex(), 1 );
    BOOST_CHECK_EQUAL( bds.GetCurrentTrackWidth(), size1 );

    // First "Previous" press from the placeholder must roll over to the last real size.
    bds.SetTrackWidthIndex( 0 );
    decIndex();
    BOOST_CHECK_EQUAL( bds.GetTrackWidthIndex(), 3 );
    BOOST_CHECK_EQUAL( bds.GetCurrentTrackWidth(), size3 );
}


/**
 * Highest-risk path of the #24402 fix. BOARD_DESIGN_SETTINGS sets m_resetParamsIfMissing = false
 * because its params are seeded from the .kicad_pcb parser before the project JSON loads. A
 * non-default value absent from the project JSON must not be reset on load and must survive a
 * save/reload round-trip through the parent -- the "absent-but-default counts as a match" logic
 * must never drop a genuine board value.
 */
BOOST_AUTO_TEST_CASE( SeededBoardValueSurvivesRoundTrip )
{
    BDS_TEST_PARENT parent;

    ( *parent.Internals() )["/board/design_settings"_json_pointer] =
            nlohmann::json{ { "meta", { { "version", 2 } } } };

    const int negativeValue = pcbIUScale.mmToIU( -0.1 );

    {
        BOARD_DESIGN_SETTINGS bds( &parent, "board.design_settings" );

        bds.m_SilkClearance = negativeValue;
        bds.LoadFromFile();
        BOOST_CHECK_EQUAL( bds.m_SilkClearance, negativeValue );

        bds.SaveToFile();
    }

    BOARD_DESIGN_SETTINGS reloaded( &parent, "board.design_settings" );
    reloaded.LoadFromFile();
    BOOST_CHECK_EQUAL( reloaded.m_SilkClearance, negativeValue );
}


// A hand-edited preset holding the wrong type must not take the presets after it down with it.
BOOST_AUTO_TEST_CASE( OneMalformedPresetDoesNotDropTheRest )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    nlohmann::json js = nlohmann::json::array();

    for( int i = 0; i < 3; ++i )
    {
        nlohmann::json entry = {};
        entry["name"] = "preset" + std::to_string( i );
        entry["start_layer"] = (int) F_Cu;
        entry["end_layer"] = (int) In1_Cu;

        // The middle one carries its size as a string, the way a hand edit would leave it.
        entry["via_size"] = ( i == 1 ) ? nlohmann::json( "0.25" ) : nlohmann::json( 0.25 );
        js.push_back( entry );
    }

    bds.Set( "via_stack_presets", js );
    bds.m_ViaStackPresets.clear();
    bds.Load();

    BOOST_REQUIRE_EQUAL( bds.m_ViaStackPresets.size(), 3u );
    BOOST_CHECK_EQUAL( bds.m_ViaStackPresets[2].m_Name, wxS( "preset2" ) );

    // The unreadable size falls back rather than carrying a garbage value.
    BOOST_CHECK_EQUAL( bds.m_ViaStackPresets[1].m_ViaSize, 0 );
    BOOST_CHECK_EQUAL( bds.m_ViaStackPresets[2].m_ViaSize, pcbIUScale.mmToIU( 0.25 ) );
}


// A hand-edited pitch has to be bounded, or the hop position arithmetic overflows.
BOOST_AUTO_TEST_CASE( AnAbsurdPresetPitchIsClampedOnLoad )
{
    BOARD_DESIGN_SETTINGS& bds = m_board->GetDesignSettings();

    nlohmann::json entry = {};
    entry["name"] = "silly";
    entry["start_layer"] = (int) F_Cu;
    entry["end_layer"] = (int) In1_Cu;
    entry["staggered"] = true;
    entry["pitch"] = 100000.0;

    nlohmann::json js = nlohmann::json::array();
    js.push_back( entry );

    bds.Set( "via_stack_presets", js );
    bds.m_ViaStackPresets.clear();
    bds.Load();

    BOOST_REQUIRE_EQUAL( bds.m_ViaStackPresets.size(), 1u );
    BOOST_CHECK_EQUAL( bds.m_ViaStackPresets[0].m_Pitch, pcbIUScale.mmToIU( MAX_MICROVIA_STACK_PITCH_MM ) );
}


// A save after migration drops the keys it renamed but keeps keys this build does not know
BOOST_AUTO_TEST_CASE( MigratedSaveDropsRenamedKeys )
{
    nlohmann::json saved = SaveCtrlBoard(
            []( nlohmann::json& aDoc )
            {
                aDoc["from_a_newer_kicad"] = true;
                aDoc["board"]["design_settings"]["rule_severities"]["from_a_newer_kicad"] = "ignore";
            } );

    const nlohmann::json& bds = saved["board"]["design_settings"];

    BOOST_CHECK( !bds["rules"].contains( "min_text_thickness" ) );
    BOOST_CHECK( bds["rules"].contains( "min_silk_line_width" ) );
    BOOST_CHECK( !bds["rule_severities"].contains( "text_thickness" ) );
    BOOST_CHECK( bds["rule_severities"].contains( "line_width" ) );
    BOOST_CHECK( saved.contains( "from_a_newer_kicad" ) );
    BOOST_CHECK( bds["rule_severities"].contains( "from_a_newer_kicad" ) );
}


// A project saved before the default font existed loads with no default font in any layer class and saves
// the same settings plus the new keys, which hold that (empty) default
BOOST_AUTO_TEST_CASE( ProjectWithoutDefaultFontStaysUnset )
{
    std::filesystem::path sourcePath = std::filesystem::path( KI_TEST::GetTestDataRootDir() ) / "common" / "git"
                                       / "mdw_ctrl_board" / "ctrl-board.kicad_pro";
    std::ifstream         source( sourcePath );
    nlohmann::json        original = nlohmann::json::parse( source );

    BOOST_REQUIRE( !original["board"]["design_settings"]["defaults"].contains( "silk_text_font" ) );

    nlohmann::json saved = SaveCtrlBoard(
            []( nlohmann::json& )
            {
            } );

    nlohmann::json defaults = saved["board"]["design_settings"]["defaults"];

    for( const char* layerClass : { "silk", "copper", "fab", "other" } )
    {
        std::string key = std::string( layerClass ) + "_text_font";

        BOOST_REQUIRE( defaults.contains( key ) );
        BOOST_CHECK_EQUAL( defaults.value( key, "x" ), "" );
        defaults.erase( key );
    }

    // Everything else in the defaults is as it was
    BOOST_CHECK( defaults == original["board"]["design_settings"]["defaults"] );
}


// A face chosen for a layer class is saved and loaded back, per class
BOOST_AUTO_TEST_CASE( DefaultFontRoundTrip )
{
    nlohmann::json saved = SaveCtrlBoard(
            []( nlohmann::json& aDoc )
            {
                nlohmann::json& defaults = aDoc["board"]["design_settings"]["defaults"];

                defaults["silk_text_font"] = "Monaspace Xenon";
                defaults["fab_text_font"] = "KiCad Font";
            } );

    const nlohmann::json& defaults = saved["board"]["design_settings"]["defaults"];

    BOOST_CHECK_EQUAL( defaults.value( "silk_text_font", "" ), "Monaspace Xenon" );
    BOOST_CHECK_EQUAL( defaults.value( "fab_text_font", "" ), "KiCad Font" );
    BOOST_CHECK_EQUAL( defaults.value( "copper_text_font", "x" ), "" );
    BOOST_CHECK_EQUAL( defaults.value( "other_text_font", "x" ), "" );
}


// Keys converted at load time outside a migration keep their value under the current key only
BOOST_AUTO_TEST_CASE( LoadTimeConvertedKeysDropOnSave )
{
    nlohmann::json saved = SaveCtrlBoard(
            []( nlohmann::json& aDoc )
            {
                nlohmann::json& severities = aDoc["board"]["design_settings"]["rule_severities"];

                // The fixture carries both hole keys, and only the old one exercises its conversion
                severities.erase( "hole_to_hole" );
                severities["legacy_no_courtyard_defined"] = true;
                severities["legacy_courtyards_overlap"] = false;
            } );

    const nlohmann::json& bds = saved["board"]["design_settings"];
    const nlohmann::json& severities = bds["rule_severities"];

    BOOST_CHECK( !severities.contains( "hole_near_hole" ) );
    BOOST_CHECK_EQUAL( severities.value( "hole_to_hole", "" ), "error" );
    BOOST_CHECK( !severities.contains( "legacy_no_courtyard_defined" ) );
    BOOST_CHECK_EQUAL( severities.value( "missing_courtyard", "" ), "error" );
    BOOST_CHECK( !severities.contains( "legacy_courtyards_overlap" ) );
    BOOST_CHECK_EQUAL( severities.value( "courtyards_overlap", "" ), "ignore" );
    BOOST_CHECK( !bds.contains( "rule_severitieslegacy_no_courtyard_defined" ) );
    BOOST_CHECK( !bds.contains( "rule_severitieslegacy_courtyards_overlap" ) );
}


// A board attached after the frame's blank one, as on the project manager path, still reads the old key
BOOST_AUTO_TEST_CASE( LaterBoardReadsOldHoleSeverity )
{
    KI_TEST::SCOPED_TEMP_DIR dir( "kicad_qa_bds_later_board" );

    LoadCtrlBoard( dir.Path(),
                   []( nlohmann::json& aDoc )
                   {
                       aDoc["board"]["design_settings"]["rule_severities"].erase( "hole_to_hole" );
                   } );

    auto board = std::make_unique<BOARD>();

    m_board->SetProject( &m_settingsManager.Prj() );
    board->SetProject( &m_settingsManager.Prj() );

    BOOST_CHECK( board->GetDesignSettings().GetSeverity( DRCE_DRILLED_HOLES_TOO_CLOSE ) == RPT_SEVERITY_ERROR );

    board->ClearProject();
    m_board->ClearProject();
    m_settingsManager.UnloadProject( &m_settingsManager.Prj(), false );
}


// A 5.1 project import converts its courtyard rules and keeps external zone fillets as 5.1 did
BOOST_AUTO_TEST_CASE( LegacyProjectImportKeepsCourtyardRulesAndFillets )
{
    namespace fs = std::filesystem;

    KI_TEST::SCOPED_TEMP_DIR dir( "kicad_qa_bds_legacy_import" );

    std::ifstream     source( fs::path( KI_TEST::GetPcbnewTestDataDir() ) / "issue4257.pro" );
    std::stringstream legacy;
    legacy << source.rdbuf();

    // The file's values match the defaults, so flip them to tell a conversion apart
    std::string text = legacy.str();

    auto flip =
            [&]( const std::string& aFrom, const std::string& aTo )
            {
                size_t pos = text.find( aFrom );
                BOOST_REQUIRE( pos != std::string::npos );
                text.replace( pos, aFrom.size(), aTo );
            };

    flip( "RequireCourtyardDefinitions=0", "RequireCourtyardDefinitions=1" );
    flip( "ProhibitOverlappingCourtyards=1", "ProhibitOverlappingCourtyards=0" );

    std::ofstream( dir.Path() / "issue4257.pro" ) << text;

    fs::path proPath = dir.Path() / "issue4257.kicad_pro";

    BOOST_REQUIRE( m_settingsManager.LoadProject( wxString::FromUTF8( proPath.string() ) ) );

    auto board = std::make_unique<BOARD>();

    m_board->SetProject( &m_settingsManager.Prj() );
    board->SetProject( &m_settingsManager.Prj() );

    BOARD_DESIGN_SETTINGS& bds = board->GetDesignSettings();

    BOOST_CHECK( bds.GetSeverity( DRCE_MISSING_COURTYARD ) == RPT_SEVERITY_ERROR );
    BOOST_CHECK( bds.GetSeverity( DRCE_OVERLAPPING_FOOTPRINTS ) == RPT_SEVERITY_IGNORE );
    BOOST_CHECK( bds.m_ZoneKeepExternalFillets );

    board->ClearProject();
    m_board->ClearProject();
    m_settingsManager.UnloadProject( &m_settingsManager.Prj(), false );
}


BOOST_AUTO_TEST_SUITE_END()

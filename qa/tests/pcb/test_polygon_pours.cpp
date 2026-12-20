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
 * Altium-style polygon pours (#298): what "Modified" means, the counts the Tools > Polygon Pours captions show, and
 * shelving and restoring through a save and a reload.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <pcb_marker.h>
#include <pcbnew_settings.h>
#include <settings/json_settings_internals.h>
#include <pcb_utils/board_test_utils.h>
#include <zones.h>
#include <pcb_utils/board_file_utils.h>
#include <properties/property.h>
#include <zone.h>
#include <footprint.h>
#include <settings/settings_manager.h>
#include <zone_pour_state.h>
#include <zone_settings.h>
#include <pcb_painter.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <vector>


namespace
{

/// A copper pour on \a aLayer with a square outline, as if it had been placed and poured.
ZONE* addPour( BOARD& aBoard, PCB_LAYER_ID aLayer, int aOffset, bool aIsPoured )
{
    ZONE* zone = new ZONE( &aBoard );

    zone->SetLayer( aLayer );
    zone->SetZoneName( wxString::Format( wxS( "Pour %d" ), aOffset ) );
    zone->AppendCorner( VECTOR2I( aOffset, 0 ), -1 );
    zone->AppendCorner( VECTOR2I( aOffset + 1000000, 0 ), -1 );
    zone->AppendCorner( VECTOR2I( aOffset + 1000000, 1000000 ), -1 );
    zone->AppendCorner( VECTOR2I( aOffset, 1000000 ), -1 );
    zone->SetNeedRefill( false );
    zone->SetIsFilled( aIsPoured );

    aBoard.Add( zone );
    return zone;
}

} // namespace


BOOST_AUTO_TEST_SUITE( PolygonPours )


BOOST_AUTO_TEST_CASE( ModifiedIsNeedsRefillOrNeverPoured )
{
    BOARD board;
    ZONE* pour = addPour( board, F_Cu, 0, true );

    BOOST_CHECK( POLYGON_POURS::IsPour( *pour ) );
    BOOST_CHECK( !POLYGON_POURS::IsModified( *pour ) );

    // a change of the outline or of the settings sets the flag the zone already has
    pour->SetNeedRefill( true );
    BOOST_CHECK( POLYGON_POURS::IsModified( *pour ) );

    pour->SetNeedRefill( false );
    pour->SetThermalReliefGap( pour->GetThermalReliefGap() + 1000 );
    BOOST_CHECK_MESSAGE( POLYGON_POURS::IsModified( *pour ), "a settings change makes the pour modified" );

    // a pour that has never been poured is modified, and a fill (which clears both) makes it clean again
    ZONE* fresh = addPour( board, B_Cu, 5000000, false );
    BOOST_CHECK( POLYGON_POURS::IsModified( *fresh ) );

    fresh->SetIsFilled( true );
    fresh->SetNeedRefill( false );
    BOOST_CHECK( !POLYGON_POURS::IsModified( *fresh ) );
}


BOOST_AUTO_TEST_CASE( RuleAreasAndTeardropsAreNotPours )
{
    BOARD board;
    ZONE* keepout = addPour( board, F_Cu, 0, false );
    keepout->SetIsRuleArea( true );

    ZONE* teardrop = addPour( board, F_Cu, 2000000, false );
    teardrop->SetTeardropAreaType( TEARDROP_TYPE::TD_VIAPAD );

    ZONE* graphicLayer = addPour( board, F_SilkS, 4000000, false );

    BOOST_CHECK( !POLYGON_POURS::IsPour( *keepout ) );
    BOOST_CHECK( !POLYGON_POURS::IsPour( *teardrop ) );
    BOOST_CHECK( !POLYGON_POURS::IsPour( *graphicLayer ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( board ).m_all, 0 );
}


BOOST_AUTO_TEST_CASE( CountsFollowTheStateOfThePours )
{
    BOARD board;
    ZONE* first = addPour( board, F_Cu, 0, true );
    ZONE* second = addPour( board, F_Cu, 2000000, true );
    ZONE* third = addPour( board, B_Cu, 4000000, false );

    std::vector<ZONE*>    selected = { first, third };
    POLYGON_POURS::COUNTS counts = POLYGON_POURS::Count( board, &selected );

    BOOST_CHECK_EQUAL( counts.m_all, 3 );
    BOOST_CHECK_EQUAL( counts.m_shelvable, 3 );
    BOOST_CHECK_EQUAL( counts.m_shelved, 0 );
    BOOST_CHECK_EQUAL( counts.m_modified, 1 );
    BOOST_CHECK_EQUAL( counts.m_selected, 2 );

    BOOST_CHECK_EQUAL( POLYGON_POURS::ShelveCaption( counts ), wxString( wxS( "S&helve 3 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RestoreCaption( counts ), wxString( wxS( "R&estore 0 Shelved Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourAllCaption( counts ), wxString( wxS( "Repour &All 3 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourSelectedCaption( counts ),
                       wxString( wxS( "&Repour Selected 2 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourModifiedCaption( counts ),
                       wxString( wxS( "Repour M&odified 1 Polygon(s)" ) ) );

    POLYGON_POURS::Shelve( *second );
    counts = POLYGON_POURS::Count( board, &selected );

    BOOST_CHECK_EQUAL( counts.m_all, 3 );
    BOOST_CHECK_EQUAL( counts.m_shelvable, 2 );
    BOOST_CHECK_EQUAL( counts.m_shelved, 1 );
    BOOST_CHECK_EQUAL( POLYGON_POURS::ShelveCaption( counts ), wxString( wxS( "S&helve 2 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RestoreCaption( counts ), wxString( wxS( "R&estore 1 Shelved Polygon(s)" ) ) );

    // a shelved pour is neither selected for a repour nor modified
    selected.push_back( second );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( board, &selected ).m_selected, 2 );
    BOOST_CHECK( !POLYGON_POURS::IsModified( *second ) );
}


BOOST_AUTO_TEST_CASE( ShelveHidesAndUnfillsAndRestoreBringsThemBackModified )
{
    BOARD board;
    ZONE* pour = addPour( board, F_Cu, 0, true );

    POLYGON_POURS::Shelve( *pour );

    BOOST_CHECK( pour->IsShelved() );
    BOOST_CHECK( !pour->IsFilled() );
    BOOST_CHECK_EQUAL( pour->Outline()->OutlineCount(), 1 );

    POLYGON_POURS::Restore( *pour );

    BOOST_CHECK( !pour->IsShelved() );
    BOOST_CHECK( !pour->IsFilled() );
    BOOST_CHECK( POLYGON_POURS::IsModified( *pour ) );
    BOOST_CHECK_EQUAL( pour->Outline()->OutlineCount(), 1 );

    // an undo step copies the zone, and the copy keeps the state
    POLYGON_POURS::Shelve( *pour );
    ZONE copy( *pour );
    BOOST_CHECK( copy.IsShelved() );
}


BOOST_AUTO_TEST_CASE( ShelvedStateSurvivesASaveAndAReloadFromTheBoardFileAlone )
{
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "kictium_shelved_pours";
    std::filesystem::remove_all( directory );
    std::filesystem::create_directories( directory );

    BOARD      board;
    ZONE*      kept = addPour( board, F_Cu, 0, true );
    ZONE*      shelved = addPour( board, B_Cu, 2000000, true );
    const KIID shelvedId = shelved->m_Uuid;

    POLYGON_POURS::Shelve( *shelved );

    // no project file, so no .kicad_prl: the board file is the only place the state can be
    const std::filesystem::path boardPath = directory / "shelved.kicad_pcb";
    KI_TEST::DumpBoardToFile( board, boardPath );

    BOOST_CHECK( !std::filesystem::exists( directory / "shelved.kicad_prl" ) );

    std::unique_ptr<BOARD> reloaded = KI_TEST::ReadBoardFromFileOrStream( boardPath.string() );
    BOOST_REQUIRE( reloaded );
    BOOST_REQUIRE_EQUAL( reloaded->Zones().size(), 2u );

    int shelvedCount = 0;

    for( ZONE* zone : reloaded->Zones() )
    {
        if( zone->m_Uuid == kept->m_Uuid )
        {
            BOOST_CHECK( !zone->IsShelved() );
        }
        else
        {
            BOOST_CHECK( zone->m_Uuid == shelvedId );
            BOOST_CHECK( zone->IsShelved() );
            BOOST_CHECK( !zone->IsFilled() );
            BOOST_CHECK_EQUAL( zone->Outline()->OutlineCount(), 1 );
            ++shelvedCount;
        }
    }

    BOOST_CHECK_EQUAL( shelvedCount, 1 );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( *reloaded ).m_shelved, 1 );

    // restoring takes the property out of the file again
    for( ZONE* zone : reloaded->Zones() )
    {
        if( zone->IsShelved() )
            POLYGON_POURS::Restore( *zone );
    }

    KI_TEST::DumpBoardToFile( *reloaded, boardPath );
    std::unique_ptr<BOARD> restored = KI_TEST::ReadBoardFromFileOrStream( boardPath.string() );
    BOOST_REQUIRE( restored );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( *restored ).m_shelved, 0 );

    std::filesystem::remove_all( directory );
}


// The Polygon Pour Manager's Outline Vertices table (#298): a row per corner of each outline and hole, moving a corner,
// adding one halfway along the edge to the next (the last corner's edge closes back to the first), and removing one,
// but never below three corners. Each edit marks the pour modified.
BOOST_AUTO_TEST_CASE( TheOutlineVerticesTableEditsTheCorners )
{
    BOARD board;
    ZONE* pour = addPour( board, F_Cu, 0, true );

    // a square hole in the middle of the square outline
    pour->Outline()->NewHole();
    pour->Outline()->Append( 250000, 250000, 0, 0 );
    pour->Outline()->Append( 750000, 250000, 0, 0 );
    pour->Outline()->Append( 750000, 750000, 0, 0 );

    std::vector<POLYGON_POURS::OUTLINE_VERTEX> rows = POLYGON_POURS::OutlineVertices( *pour );

    BOOST_REQUIRE_EQUAL( rows.size(), 7u );
    BOOST_CHECK_EQUAL( rows[0].m_hole, -1 );
    BOOST_CHECK_EQUAL( rows[3].m_index, 3 );
    BOOST_CHECK_EQUAL( rows[4].m_hole, 0 );
    BOOST_CHECK_EQUAL( rows[4].m_index, 0 );
    BOOST_CHECK( rows[1].m_position == VECTOR2I( 1000000, 0 ) );
    BOOST_CHECK( !POLYGON_POURS::IsModified( *pour ) );

    BOOST_CHECK( POLYGON_POURS::MoveOutlineVertex( *pour, 1, VECTOR2I( 1200000, -100000 ) ) );
    BOOST_CHECK( pour->Outline()->COutline( 0 ).CPoint( 1 ) == VECTOR2I( 1200000, -100000 ) );
    BOOST_CHECK( POLYGON_POURS::IsModified( *pour ) );

    // adding after the outline's last corner goes halfway back to its first, in the outline, not the hole
    BOOST_CHECK( POLYGON_POURS::InsertOutlineVertex( *pour, 3 ) );
    rows = POLYGON_POURS::OutlineVertices( *pour );
    BOOST_REQUIRE_EQUAL( rows.size(), 8u );
    BOOST_CHECK_EQUAL( rows[4].m_hole, -1 );
    BOOST_CHECK( rows[4].m_position == VECTOR2I( 0, 500000 ) );
    BOOST_CHECK_EQUAL( pour->Outline()->CHole( 0, 0 ).PointCount(), 3 );

    // the hole has three corners, so none can go; the outline has five, so one can
    BOOST_CHECK( !POLYGON_POURS::RemoveOutlineVertex( *pour, 6 ) );
    BOOST_CHECK_EQUAL( pour->Outline()->CHole( 0, 0 ).PointCount(), 3 );
    BOOST_CHECK( POLYGON_POURS::RemoveOutlineVertex( *pour, 4 ) );
    BOOST_CHECK_EQUAL( pour->Outline()->COutline( 0 ).PointCount(), 4 );

    BOOST_CHECK( !POLYGON_POURS::MoveOutlineVertex( *pour, 7, VECTOR2I( 0, 0 ) ) );
    BOOST_CHECK( !POLYGON_POURS::InsertOutlineVertex( *pour, 7 ) );
}


// An outline-only pour (the None fill, #298) is never filled, by the filler or after a load from a program that filled
// it, and so is never modified; the state is saved in the board file.
BOOST_AUTO_TEST_CASE( AnOutlineOnlyPourIsNeverFilled )
{
    BOARD board;
    ZONE* outlineOnly = addPour( board, F_Cu, 0, true );
    ZONE* solid = addPour( board, F_Cu, 2000000, false );

    auto engine = std::make_shared<DRC_ENGINE>( &board, &board.GetDesignSettings() );
    engine->InitEngine( wxFileName() );
    board.GetDesignSettings().m_DRCEngine = engine;

    outlineOnly->SetOutlineOnly( true );
    BOOST_CHECK( outlineOnly->IsOutlineOnly() );
    BOOST_CHECK( !outlineOnly->IsFilled() );
    BOOST_CHECK( !POLYGON_POURS::IsModified( *outlineOnly ) );
    BOOST_CHECK( POLYGON_POURS::IsModified( *solid ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( board ).m_modified, 1 );

    KI_TEST::FillZones( &board );

    BOOST_CHECK( !outlineOnly->IsFilled() );
    BOOST_CHECK( !outlineOnly->HasFilledPolysForLayer( F_Cu )
                 || outlineOnly->GetFilledPolysList( F_Cu )->OutlineCount() == 0 );
    BOOST_CHECK( solid->IsFilled() );

    for( const PROPERTY_BASE* property : outlineOnly->GetDynamicProperties() )
        BOOST_CHECK( !property->Name().Lower().StartsWith( wxS( "kictium_" ) ) );

    // a program that does not know the state may fill the pour; the fill is dropped on load
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "kictium_outline_only";
    std::filesystem::remove_all( directory );
    std::filesystem::create_directories( directory );
    const std::filesystem::path boardPath = directory / "outline_only.kicad_pcb";

    outlineOnly->SetFilledPolysList( F_Cu, *outlineOnly->Outline() );
    outlineOnly->SetIsFilled( true );
    KI_TEST::DumpBoardToFile( board, boardPath );

    std::unique_ptr<BOARD> reloaded = KI_TEST::ReadBoardFromFileOrStream( boardPath.string() );
    BOOST_REQUIRE( reloaded );
    POLYGON_POURS::UnfillShelved( *reloaded );

    for( ZONE* zone : reloaded->Zones() )
    {
        BOOST_CHECK_EQUAL( zone->IsOutlineOnly(), zone->m_Uuid == outlineOnly->m_Uuid );

        if( zone->IsOutlineOnly() )
        {
            BOOST_CHECK( !zone->IsFilled() );
            BOOST_CHECK( !POLYGON_POURS::IsModified( *zone ) );
        }
    }

    // given a fill again, it is a pour to be poured
    outlineOnly->SetOutlineOnly( false );
    BOOST_CHECK( POLYGON_POURS::IsModified( *outlineOnly ) );

    std::filesystem::remove_all( directory );
}


// Altium's Remove Dead Copper and Remove Islands Less Than on KiCad's one island setting, and Remove Necks Less Than
// on its minimum width, both ways (#298).
BOOST_AUTO_TEST_CASE( AltiumsIslandAndNeckOptionsMapOntoKiCadsSettings )
{
    using POLYGON_POURS::IslandRemovalFor;

    BOOST_CHECK( IslandRemovalFor( true, false ) == ISLAND_REMOVAL_MODE::ALWAYS );
    BOOST_CHECK( IslandRemovalFor( true, true ) == ISLAND_REMOVAL_MODE::ALWAYS );
    BOOST_CHECK( IslandRemovalFor( false, true ) == ISLAND_REMOVAL_MODE::AREA );
    BOOST_CHECK( IslandRemovalFor( false, false ) == ISLAND_REMOVAL_MODE::NEVER );

    for( ISLAND_REMOVAL_MODE mode :
         { ISLAND_REMOVAL_MODE::ALWAYS, ISLAND_REMOVAL_MODE::AREA, ISLAND_REMOVAL_MODE::NEVER } )
    {
        BOOST_CHECK( IslandRemovalFor( POLYGON_POURS::IsRemovingDeadCopper( mode ),
                                       POLYGON_POURS::IsRemovingSmallIslands( mode ) )
                     == mode );
    }

    const int smallest = pcbIUScale.mmToIU( ZONE_THICKNESS_MIN_VALUE_MM );

    BOOST_CHECK_EQUAL( POLYGON_POURS::MinimumWidthFor( true, pcbIUScale.mmToIU( 0.127 ) ), pcbIUScale.mmToIU( 0.127 ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::MinimumWidthFor( false, pcbIUScale.mmToIU( 0.127 ) ), smallest );
    BOOST_CHECK_EQUAL( POLYGON_POURS::MinimumWidthFor( true, 0 ), smallest );
    BOOST_CHECK( POLYGON_POURS::IsRemovingNecks( pcbIUScale.mmToIU( 0.127 ) ) );
    BOOST_CHECK( !POLYGON_POURS::IsRemovingNecks( smallest ) );
}


// The Polygon Pour Manager's Shelving..., Locking... and Violations... menus (#298): each change acts on the pours it
// alters and leaves the rest, and a rule area is never one of them.
BOOST_AUTO_TEST_CASE( AManagerChangeActsOnThePoursItAlters )
{
    using POLYGON_POURS::POUR_CHANGE;

    BOARD board;
    ZONE* locked = addPour( board, F_Cu, 0, true );
    ZONE* free = addPour( board, F_Cu, 2000000, true );
    ZONE* keepout = new ZONE( &board );
    keepout->SetIsRuleArea( true );
    keepout->SetLayer( F_Cu );
    board.Add( keepout );

    locked->SetLocked( true );

    std::vector<ZONE*> everything = { locked, free, keepout, nullptr };
    std::vector<ZONE*> changed = POLYGON_POURS::Change( everything, POUR_CHANGE::LOCK );

    BOOST_CHECK( changed == std::vector<ZONE*>{ free } );
    BOOST_CHECK( locked->IsLocked() && free->IsLocked() );
    BOOST_CHECK( !keepout->IsLocked() );
    BOOST_CHECK( POLYGON_POURS::Change( everything, POUR_CHANGE::LOCK ).empty() );

    BOOST_CHECK_EQUAL( POLYGON_POURS::Change( { free }, POUR_CHANGE::UNLOCK ).size(), 1u );
    BOOST_CHECK( locked->IsLocked() && !free->IsLocked() );

    BOOST_CHECK_EQUAL( POLYGON_POURS::Change( everything, POUR_CHANGE::IGNORE_VIOLATIONS ).size(), 2u );
    BOOST_CHECK( locked->IsIgnoringOnlineDrc() && free->IsIgnoringOnlineDrc() );
    BOOST_CHECK( !keepout->IsIgnoringOnlineDrc() );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Change( { locked }, POUR_CHANGE::KEEP_VIOLATIONS ).size(), 1u );
    BOOST_CHECK( !locked->IsIgnoringOnlineDrc() && free->IsIgnoringOnlineDrc() );

    // Shelve and Unshelve are the T G H and T G E of before: shelved unfilled, unshelved unpoured and modified
    BOOST_CHECK_EQUAL( POLYGON_POURS::Change( everything, POUR_CHANGE::SHELVE ).size(), 2u );
    BOOST_CHECK( locked->IsShelved() && !locked->IsFilled() );
    BOOST_CHECK( POLYGON_POURS::Change( everything, POUR_CHANGE::SHELVE ).empty() );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Change( { free }, POUR_CHANGE::UNSHELVE ).size(), 1u );
    BOOST_CHECK( !free->IsShelved() && POLYGON_POURS::IsModified( *free ) );
    BOOST_CHECK( locked->IsShelved() );
}


// The Repour... menu: Modified, Selected and Violating Polygons, and Force Repour All, none of them a shelved pour.
// Violating is a pour some DRC marker names, a waived marker aside.
BOOST_AUTO_TEST_CASE( TheRepourMenuFindsModifiedSelectedViolatingAndAll )
{
    using POLYGON_POURS::REPOUR_SCOPE;

    BOARD board;
    ZONE* poured = addPour( board, F_Cu, 0, true );
    ZONE* modified = addPour( board, F_Cu, 2000000, true );
    ZONE* violating = addPour( board, B_Cu, 4000000, true );
    ZONE* waived = addPour( board, B_Cu, 6000000, true );
    ZONE* shelved = addPour( board, B_Cu, 8000000, true );

    modified->SetNeedRefill( true );
    POLYGON_POURS::Shelve( *shelved );

    auto addMarker = [&]( ZONE* aPour, bool aIsExcluded )
    {
        std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_CLEARANCE );
        item->SetItems( aPour );

        PCB_MARKER* marker = new PCB_MARKER( item, VECTOR2I( 0, 0 ) );
        marker->SetExcluded( aIsExcluded );
        board.Add( marker );
    };

    addMarker( violating, false );
    addMarker( waived, true );
    addMarker( shelved, false );

    const std::vector<ZONE*> zones( board.Zones().begin(), board.Zones().end() );

    // Tools > Polygon Pours counts the same pours: the waived and the shelved one are not among them
    BOOST_CHECK( POLYGON_POURS::ViolatingPours( board ) == std::vector<ZONE*>{ violating } );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( board ).m_violating, 1 );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourViolatingCaption( POLYGON_POURS::Count( board ) ),
                       wxString( wxS( "Repour &Violating 1 Polygon(s)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( BOARD() ).m_violating, 0 );

    BOOST_CHECK( POLYGON_POURS::PoursToRepour( board, zones, nullptr, REPOUR_SCOPE::MODIFIED_POURS )
                 == std::vector<ZONE*>{ modified } );
    BOOST_CHECK( POLYGON_POURS::PoursToRepour( board, zones, poured, REPOUR_SCOPE::SELECTED_POURS )
                 == std::vector<ZONE*>{ poured } );
    BOOST_CHECK( POLYGON_POURS::PoursToRepour( board, zones, shelved, REPOUR_SCOPE::SELECTED_POURS ).empty() );
    BOOST_CHECK( POLYGON_POURS::PoursToRepour( board, zones, nullptr, REPOUR_SCOPE::VIOLATING_POURS )
                 == std::vector<ZONE*>{ violating } );
    BOOST_CHECK( ( POLYGON_POURS::PoursToRepour( board, zones, nullptr, REPOUR_SCOPE::ALL_POURS )
                   == std::vector<ZONE*>{ poured, modified, violating, waived } ) );

    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourScopeCaption( REPOUR_SCOPE::MODIFIED_POURS, 1 ),
                       wxString( wxS( "&Modified Polygons (1)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourScopeCaption( REPOUR_SCOPE::SELECTED_POURS, 0 ),
                       wxString( wxS( "&Selected Polygons (0)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourScopeCaption( REPOUR_SCOPE::VIOLATING_POURS, 1 ),
                       wxString( wxS( "&Violating Polygons (1)" ) ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepourScopeCaption( REPOUR_SCOPE::ALL_POURS, 4 ),
                       wxString( wxS( "&Force Repour All Polygons" ) ) );
}


// Preferences > Polygon Rebuild: which pours an edit repours, by the two options (#298). Both are off by default.
BOOST_AUTO_TEST_CASE( ThePolygonRebuildOptionsPickThePoursAnEditRepours )
{
    BOARD board;
    ZONE* edited = addPour( board, F_Cu, 0, true );
    ZONE* beneath = addPour( board, F_Cu, 2000000, true );
    ZONE* other = addPour( board, B_Cu, 4000000, true );
    ZONE* shelved = addPour( board, F_Cu, 6000000, true );
    ZONE* outlineOnly = addPour( board, F_Cu, 8000000, true );
    ZONE* keepout = addPour( board, F_Cu, 10000000, false );

    POLYGON_POURS::Shelve( *shelved );
    outlineOnly->SetOutlineOnly( true );
    keepout->SetIsRuleArea( true );

    // an edit of one pour damages it and the pours its area reaches; the unreached pour is not named
    const std::vector<ZONE*> modified{ edited };
    const std::vector<ZONE*> damaged{ edited, beneath, shelved, outlineOnly, keepout };
    const std::vector<ZONE*> none;

    using POLYGON_POURS::PoursToRepourAfterEdit;

    BOOST_CHECK( PoursToRepourAfterEdit( false, false, modified, damaged ).empty() );

    // After Modification: the pour the edit modified, and no other
    BOOST_CHECK( PoursToRepourAfterEdit( true, false, modified, damaged ) == std::vector<ZONE*>{ edited } );
    BOOST_CHECK( PoursToRepourAfterEdit( true, false, none, damaged ).empty() );

    // Dependent: the pours the edit's copper reaches, not the pour edited, nor a shelved, outline-only or non-pour one
    BOOST_CHECK( PoursToRepourAfterEdit( false, true, modified, damaged ) == std::vector<ZONE*>{ beneath } );
    BOOST_CHECK( PoursToRepourAfterEdit( false, true, none, damaged ) == ( std::vector<ZONE*>{ edited, beneath } ) );
    BOOST_CHECK( PoursToRepourAfterEdit( false, true, modified, none ).empty() );

    // both: each pour once, the modified one first
    BOOST_CHECK( PoursToRepourAfterEdit( true, true, modified, damaged ) == ( std::vector<ZONE*>{ edited, beneath } ) );
    BOOST_CHECK( PoursToRepourAfterEdit( true, true, { edited, edited }, { other, edited, other } )
                 == ( std::vector<ZONE*>{ edited, other } ) );
}


// A commit also names the before-image of a modified pour as damaged: a copy with the pour's UUID and another address
// (#882). It is the pour that was modified, not a pour that depends on it.
BOOST_AUTO_TEST_CASE( TheBeforeImageOfAModifiedPourIsNotADependentPour )
{
    BOARD board;
    ZONE* edited = addPour( board, F_Cu, 0, true );
    ZONE* beneath = addPour( board, F_Cu, 2000000, true );

    std::unique_ptr<ZONE> image( static_cast<ZONE*>( edited->Clone() ) );

    BOOST_REQUIRE( image.get() != edited );
    BOOST_REQUIRE( image->m_Uuid == edited->m_Uuid );

    const std::vector<ZONE*> modified{ edited };
    const std::vector<ZONE*> damaged{ image.get(), beneath, edited, beneath };

    using POLYGON_POURS::PoursToRepourAfterEdit;

    BOOST_CHECK( PoursToRepourAfterEdit( false, true, modified, damaged ) == std::vector<ZONE*>{ beneath } );
    BOOST_CHECK( PoursToRepourAfterEdit( true, false, modified, damaged ) == std::vector<ZONE*>{ edited } );
    BOOST_CHECK( PoursToRepourAfterEdit( true, true, modified, damaged ) == ( std::vector<ZONE*>{ edited, beneath } ) );

    // with no pour modified, the image and the pour it copies are one dependent pour, named once
    BOOST_CHECK( PoursToRepourAfterEdit( false, true, {}, { image.get(), edited } ).size() == 1 );
}


// What a commit marks for refilling after an edit, by the auto refill and the two Polygon Rebuild options (#871)
BOOST_AUTO_TEST_CASE( ACommitRefillsByTheAutoRefillElseByThePolygonRebuildOptions )
{
    BOARD board;
    ZONE* edited = addPour( board, F_Cu, 0, true );
    ZONE* beneath = addPour( board, F_Cu, 2000000, true );
    ZONE* keepout = addPour( board, F_Cu, 4000000, false );

    keepout->SetIsRuleArea( true );

    const std::vector<ZONE*> modified{ edited };
    const std::vector<ZONE*> damaged{ edited, beneath, keepout, beneath };

    using POLYGON_POURS::PoursToRefillAfterCommit;
    using POLYGON_POURS::REPOUR_POLICY;

    // All three off: the damage is not even tracked, and nothing is refilled
    REPOUR_POLICY off;
    BOOST_CHECK( !off.IsTrackingDamage() );
    BOOST_CHECK( PoursToRefillAfterCommit( off, modified, damaged ).empty() );

    // The auto refill refills every damaged zone as the commit found them, rule areas and repeats included, and wins
    // over the two repour options
    for( bool isRepouringModified : { false, true } )
    {
        for( bool isRepouringDependent : { false, true } )
        {
            REPOUR_POLICY autoRefill{ true, isRepouringModified, isRepouringDependent };
            BOOST_CHECK( autoRefill.IsTrackingDamage() );
            BOOST_CHECK( PoursToRefillAfterCommit( autoRefill, modified, damaged ) == damaged );
        }
    }

    // Without it, each repour option tracks the damage, and the pours are PoursToRepourAfterEdit's
    REPOUR_POLICY afterModification{ false, true, false };
    REPOUR_POLICY dependent{ false, false, true };
    REPOUR_POLICY both{ false, true, true };

    BOOST_CHECK( afterModification.IsTrackingDamage() && dependent.IsTrackingDamage() && both.IsTrackingDamage() );
    BOOST_CHECK( PoursToRefillAfterCommit( afterModification, modified, damaged ) == std::vector<ZONE*>{ edited } );
    BOOST_CHECK( PoursToRefillAfterCommit( dependent, modified, damaged ) == std::vector<ZONE*>{ beneath } );
    BOOST_CHECK( ( PoursToRefillAfterCommit( both, modified, damaged ) == std::vector<ZONE*>{ edited, beneath } ) );

    for( const REPOUR_POLICY& policy : { afterModification, dependent, both } )
    {
        BOOST_CHECK( PoursToRefillAfterCommit( policy, modified, damaged )
                     == POLYGON_POURS::PoursToRepourAfterEdit( policy.isRepouringModified, policy.isRepouringDependent,
                                                               modified, damaged ) );
    }
}


// The two Polygon Rebuild options are off in a new configuration, as on the captured install, and are saved
BOOST_AUTO_TEST_CASE( ThePolygonRebuildOptionsAreOffByDefaultAndSaved )
{
    PCBNEW_SETTINGS settings;

    BOOST_CHECK( !settings.m_RepourAfterModification );
    BOOST_CHECK( !settings.m_RepourDependentPolygons );

    // off in the stored settings too
    settings.Store();

    BOOST_CHECK_EQUAL( settings.Internals()->Get<bool>( "editing.repour_after_modification" ), false );
    BOOST_CHECK_EQUAL( settings.Internals()->Get<bool>( "editing.repour_dependent_polygons" ), false );

    settings.m_RepourAfterModification = true;
    settings.m_RepourDependentPolygons = true;
    settings.Store();

    BOOST_CHECK_EQUAL( settings.Internals()->Get<bool>( "editing.repour_after_modification" ), true );
    BOOST_CHECK_EQUAL( settings.Internals()->Get<bool>( "editing.repour_dependent_polygons" ), true );
}


// Ignore On-Line DRC Violations is saved in the board file as a custom property, kept by every KiCad version as the
// shelved state is, and hidden from the properties panel.
BOOST_AUTO_TEST_CASE( IgnoringOnLineViolationsIsSavedInTheBoardFile )
{
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "kictium_ignore_online_drc";
    std::filesystem::remove_all( directory );
    std::filesystem::create_directories( directory );

    BOARD board;
    ZONE* ignoring = addPour( board, F_Cu, 0, true );
    ZONE* keeping = addPour( board, B_Cu, 2000000, true );

    ignoring->SetIgnoringOnlineDrc( true );

    for( const PROPERTY_BASE* property : ignoring->GetDynamicProperties() )
        BOOST_CHECK( !property->Name().Lower().StartsWith( wxS( "kictium_" ) ) );

    const std::filesystem::path boardPath = directory / "ignoring.kicad_pcb";
    KI_TEST::DumpBoardToFile( board, boardPath );

    std::unique_ptr<BOARD> reloaded = KI_TEST::ReadBoardFromFileOrStream( boardPath.string() );
    BOOST_REQUIRE( reloaded );

    for( ZONE* zone : reloaded->Zones() )
        BOOST_CHECK_EQUAL( zone->IsIgnoringOnlineDrc(), zone->m_Uuid == ignoring->m_Uuid );

    BOOST_CHECK( !keeping->IsIgnoringOnlineDrc() );

    std::filesystem::remove_all( directory );
}


/// The state is a custom property, which the board file format has for every item and every KiCad version reads and
/// writes back: a board that is loaded and saved again, as any version does, keeps it byte for byte.
BOOST_AUTO_TEST_CASE( ShelvedStateIsACustomPropertyThatRoundTrips )
{
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "kictium_shelved_roundtrip";
    std::filesystem::remove_all( directory );
    std::filesystem::create_directories( directory );

    BOARD board;
    addPour( board, F_Cu, 0, true );
    POLYGON_POURS::Shelve( *addPour( board, B_Cu, 2000000, true ) );

    const std::filesystem::path firstPath = directory / "first.kicad_pcb";
    const std::filesystem::path secondPath = directory / "second.kicad_pcb";

    KI_TEST::DumpBoardToFile( board, firstPath );

    std::unique_ptr<BOARD> loaded = KI_TEST::ReadBoardFromFileOrStream( firstPath.string() );
    BOOST_REQUIRE( loaded );
    KI_TEST::DumpBoardToFile( *loaded, secondPath );

    auto readAll = []( const std::filesystem::path& aPath )
    {
        std::ifstream file( aPath );
        return std::string( std::istreambuf_iterator<char>( file ), std::istreambuf_iterator<char>() );
    };

    const std::string first = readAll( firstPath );
    const std::string second = readAll( secondPath );

    // the property is written once, in the form every version parses
    BOOST_CHECK( first.find( "(custom_property \"kictium_shelved\" \"yes\")" ) != std::string::npos );
    BOOST_CHECK_EQUAL( first.find( "(custom_property", first.find( "(custom_property" ) + 1 ), std::string::npos );

    // the board file's property list carries nothing for the shelved state
    BOOST_CHECK_EQUAL( first.find( "(property \"kictium" ), std::string::npos );

    BOOST_CHECK( first == second );

    // the properties panel does not list it
    for( ZONE* zone : loaded->Zones() )
    {
        for( PROPERTY_BASE* property : zone->GetDynamicProperties() )
            BOOST_CHECK( property->Name() != wxS( "kictium_shelved" ) );
    }

    std::filesystem::remove_all( directory );
}


BOOST_AUTO_TEST_CASE( ShelvedPoursListedInTheProjectSettingsMoveIntoTheBoardOnce )
{
    BOARD board;
    ZONE* first = addPour( board, F_Cu, 0, true );
    ZONE* second = addPour( board, B_Cu, 2000000, true );

    const std::vector<wxString> listed = { second->m_Uuid.AsString() };

    // a board with no shelved state takes the list over, and the pour is unfilled as a shelved pour is
    BOOST_CHECK( POLYGON_POURS::MigrateShelvedIds( board, listed ) );
    BOOST_CHECK( !first->IsShelved() );
    BOOST_CHECK( second->IsShelved() );
    BOOST_CHECK( !second->IsFilled() );

    // a board that carries its own state ignores the list
    POLYGON_POURS::Restore( *second );
    POLYGON_POURS::Shelve( *first );
    BOOST_CHECK( !POLYGON_POURS::MigrateShelvedIds( board, listed ) );
    BOOST_CHECK( first->IsShelved() );
    BOOST_CHECK( !second->IsShelved() );

    // an empty list changes nothing
    BOARD other;
    addPour( other, F_Cu, 0, true );
    BOOST_CHECK( !POLYGON_POURS::MigrateShelvedIds( other, {} ) );

    // and the migrated board writes the state into its file
    BOARD migrated;
    ZONE* pour = addPour( migrated, F_Cu, 0, true );
    BOOST_REQUIRE( POLYGON_POURS::MigrateShelvedIds( migrated, { pour->m_Uuid.AsString() } ) );

    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "kictium_shelved_migrated";
    std::filesystem::remove_all( directory );
    std::filesystem::create_directories( directory );
    const std::filesystem::path path = directory / "migrated.kicad_pcb";

    KI_TEST::DumpBoardToFile( migrated, path );
    std::unique_ptr<BOARD> reloaded = KI_TEST::ReadBoardFromFileOrStream( path.string() );
    BOOST_REQUIRE( reloaded );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( *reloaded ).m_shelved, 1 );

    std::filesystem::remove_all( directory );
}


BOOST_AUTO_TEST_CASE( AShelvedPourThatAnotherProgramRefilledIsUnfilledOnLoad )
{
    BOARD board;
    ZONE* pour = addPour( board, F_Cu, 0, true );

    // shelved, then filled again, as a program that does not know about shelving would leave it
    POLYGON_POURS::Shelve( *pour );
    pour->SetIsFilled( true );

    POLYGON_POURS::UnfillShelved( board );

    BOOST_CHECK( pour->IsShelved() );
    BOOST_CHECK( !pour->IsFilled() );
}


BOOST_AUTO_TEST_CASE( RepouringSaysWhatAltiumSays )
{
    // The text Altium's status bar shows while Repour All or Repour Modified runs (#298)
    BOOST_CHECK_EQUAL( POLYGON_POURS::RepouringStatusText(), wxString( wxS( "Repouring all polygons..." ) ) );
}


// Place > Polygon Pour Cutout (#298): a rule area on the current layer that keeps copper pours out and nothing else
BOOST_AUTO_TEST_CASE( ACutoutIsARuleAreaThatKeepsOnlyPoursOut )
{
    BOARD         board;
    ZONE_SETTINGS settings = board.GetDesignSettings().GetDefaultZoneSettings();

    POLYGON_POURS::MakePourCutoutSettings( settings, In1_Cu );

    ZONE* cutout = addPour( board, F_Cu, 0, false );
    settings.ExportSetting( *cutout );

    BOOST_CHECK( cutout->GetIsRuleArea() );
    BOOST_CHECK( cutout->GetLayerSet() == LSET( { In1_Cu } ) );
    BOOST_CHECK( cutout->GetDoNotAllowZoneFills() );
    BOOST_CHECK( !cutout->GetDoNotAllowTracks() );
    BOOST_CHECK( !cutout->GetDoNotAllowVias() );
    BOOST_CHECK( !cutout->GetDoNotAllowPads() );
    BOOST_CHECK( !cutout->GetDoNotAllowFootprints() );
    BOOST_CHECK( !cutout->GetPlacementAreaEnabled() );
    BOOST_CHECK( cutout->GetHatchStyle() == ZONE_BORDER_DISPLAY_STYLE::NO_HATCH );

    BOOST_CHECK( POLYGON_POURS::IsPourCutout( *cutout ) );
    BOOST_CHECK( !POLYGON_POURS::IsPour( *cutout ) );
    BOOST_CHECK_EQUAL( POLYGON_POURS::Count( board ).m_all, 0 );

    // A keepout that also keeps tracks out is an ordinary rule area, drawn as one
    cutout->SetDoNotAllowTracks( true );
    BOOST_CHECK( !POLYGON_POURS::IsPourCutout( *cutout ) );

    // So is a footprint's
    FOOTPRINT* footprint = new FOOTPRINT( &board );
    board.Add( footprint );

    ZONE* footprintCutout = new ZONE( footprint );
    settings.ExportSetting( *footprintCutout );
    footprint->Add( footprintCutout );
    BOOST_CHECK( !POLYGON_POURS::IsPourCutout( *footprintCutout ) );
}


// A pour is not poured inside a cutout on its layer
BOOST_AUTO_TEST_CASE( APourIsNotPouredInsideACutout )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "notched_zones", board );

    ZONE* pour = nullptr;

    for( ZONE* zone : board->Zones() )
    {
        if( !pour && POLYGON_POURS::IsPour( *zone ) && zone->GetLayerSet().Contains( F_Cu ) )
            pour = zone;
    }

    BOOST_REQUIRE( pour );

    // A square lying wholly in the pour's copper as first poured, found on a grid over its fill
    KI_TEST::FillZones( board.get() );

    const SHAPE_POLY_SET poured = *pour->GetFilledPolysList( F_Cu );
    const BOX2I          box = poured.BBox();
    const int            side = static_cast<int>( std::min( box.GetWidth(), box.GetHeight() ) / 8 );

    auto squareAt = [&]( const VECTOR2I& aCorner )
    {
        SHAPE_POLY_SET square;
        square.NewOutline();
        square.Append( aCorner );
        square.Append( aCorner + VECTOR2I( side, 0 ) );
        square.Append( aCorner + VECTOR2I( side, side ) );
        square.Append( aCorner + VECTOR2I( 0, side ) );
        return square;
    };

    SHAPE_POLY_SET square;

    for( int row = 0; row < 8 && square.OutlineCount() == 0; ++row )
    {
        for( int column = 0; column < 8 && square.OutlineCount() == 0; ++column )
        {
            SHAPE_POLY_SET candidate =
                    squareAt( box.GetOrigin() + VECTOR2I( column * box.GetWidth() / 8, row * box.GetHeight() / 8 ) );
            SHAPE_POLY_SET outside = candidate;
            outside.BooleanSubtract( poured );

            if( outside.Area() == 0.0 )
                square = candidate;
        }
    }

    BOOST_REQUIRE_EQUAL( square.OutlineCount(), 1 );

    auto copperInside = [&]()
    {
        SHAPE_POLY_SET inside = *pour->GetFilledPolysList( F_Cu );
        inside.BooleanIntersection( square );
        return inside.Area();
    };

    BOOST_REQUIRE_GT( copperInside(), 0.0 );

    ZONE_SETTINGS settings = board->GetDesignSettings().GetDefaultZoneSettings();
    POLYGON_POURS::MakePourCutoutSettings( settings, F_Cu );

    ZONE* cutout = new ZONE( board.get() );
    settings.ExportSetting( *cutout );
    cutout->AddPolygon( square.Outline( 0 ) );
    board->Add( cutout );

    KI_TEST::FillZones( board.get() );
    BOOST_CHECK_EQUAL( copperInside(), 0.0 );
}


// Altium's Hatch Mode on KiCad's hatch lines and orientation (#298): the mode a hatch shows, what picking a mode sets,
// and a grid at a custom angle, which shows no mode, kept through the dialog's settings with the mode untouched
BOOST_AUTO_TEST_CASE( TheHatchModeReadsBackAsAltiumShowsIt )
{
    using POLYGON_POURS::HATCH_MODE;
    using POLYGON_POURS::HatchModeFor;

    struct READ_BACK
    {
        HATCH_FILL_LINES          lines;
        double                    degrees;
        std::optional<HATCH_MODE> mode;
    };

    const READ_BACK table[] = { { HATCH_FILL_LINES::GRID, 0, HATCH_MODE::DEGREES_90 },
                                { HATCH_FILL_LINES::GRID, 90, HATCH_MODE::DEGREES_90 },
                                { HATCH_FILL_LINES::GRID, 180, HATCH_MODE::DEGREES_90 },
                                { HATCH_FILL_LINES::GRID, -90, HATCH_MODE::DEGREES_90 },
                                { HATCH_FILL_LINES::GRID, 45, HATCH_MODE::DEGREES_45 },
                                { HATCH_FILL_LINES::GRID, 135, HATCH_MODE::DEGREES_45 },
                                { HATCH_FILL_LINES::GRID, -45, HATCH_MODE::DEGREES_45 },
                                { HATCH_FILL_LINES::GRID, 30, std::nullopt },
                                { HATCH_FILL_LINES::GRID, 44.5, std::nullopt },
                                { HATCH_FILL_LINES::GRID, 89.9, std::nullopt },
                                { HATCH_FILL_LINES::HORIZONTAL, 0, HATCH_MODE::HORIZONTAL },
                                { HATCH_FILL_LINES::HORIZONTAL, 30, HATCH_MODE::HORIZONTAL },
                                { HATCH_FILL_LINES::VERTICAL, 45, HATCH_MODE::VERTICAL },
                                { HATCH_FILL_LINES::VERTICAL, 30, HATCH_MODE::VERTICAL } };

    for( const READ_BACK& entry : table )
    {
        BOOST_TEST_INFO( "lines " << static_cast<int>( entry.lines ) << " at " << entry.degrees << " degrees" );
        BOOST_CHECK( HatchModeFor( entry.lines, EDA_ANGLE( entry.degrees, DEGREES_T ) ) == entry.mode );
    }

    // Picking a mode: 90 and 45 Degree set the orientation, Horizontal and Vertical leave it
    HATCH_FILL_LINES lines = HATCH_FILL_LINES::HORIZONTAL;
    EDA_ANGLE        orientation( 30.0, DEGREES_T );

    POLYGON_POURS::ApplyHatchMode( HATCH_MODE::DEGREES_90, lines, orientation );
    BOOST_CHECK( lines == HATCH_FILL_LINES::GRID );
    BOOST_CHECK_EQUAL( orientation.AsDegrees(), 0.0 );

    POLYGON_POURS::ApplyHatchMode( HATCH_MODE::DEGREES_45, lines, orientation );
    BOOST_CHECK( lines == HATCH_FILL_LINES::GRID );
    BOOST_CHECK_EQUAL( orientation.AsDegrees(), 45.0 );

    orientation = EDA_ANGLE( 30.0, DEGREES_T );
    POLYGON_POURS::ApplyHatchMode( HATCH_MODE::VERTICAL, lines, orientation );
    BOOST_CHECK( lines == HATCH_FILL_LINES::VERTICAL );
    BOOST_CHECK_EQUAL( orientation.AsDegrees(), 30.0 );

    for( HATCH_MODE mode :
         { HATCH_MODE::DEGREES_90, HATCH_MODE::DEGREES_45, HATCH_MODE::HORIZONTAL, HATCH_MODE::VERTICAL } )
    {
        POLYGON_POURS::ApplyHatchMode( mode, lines, orientation );
        BOOST_CHECK( HatchModeFor( lines, orientation ) == mode );
    }

    // A grid at 30 degrees with octagons and a minimum piece, through the dialog's settings and back with the mode
    // untouched: the settings take the zone's lines and angle as they are and give them back
    BOARD board;
    ZONE  pour( &board );
    ZONE  copy( &board );

    pour.SetFillMode( ZONE_FILL_MODE::HATCH_PATTERN );
    pour.SetHatchOrientation( EDA_ANGLE( 30.0, DEGREES_T ) );
    pour.SetHatchFillLines( HATCH_FILL_LINES::GRID );
    pour.SetSurroundingPadsWithOctagons( true );
    pour.SetMinPrimitiveLength( pcbIUScale.mmToIU( 0.3 ) );

    ZONE_SETTINGS settings;
    settings << pour;

    BOOST_CHECK( !HatchModeFor( settings.m_hatchFillLines, settings.m_HatchOrientation ).has_value() );

    settings.ExportSetting( copy );

    BOOST_CHECK_EQUAL( copy.GetHatchOrientation().AsDegrees(), 30.0 );
    BOOST_CHECK( copy.GetHatchFillLines() == HATCH_FILL_LINES::GRID );
    BOOST_CHECK( copy.IsSurroundingPadsWithOctagons() );
    BOOST_CHECK_EQUAL( copy.GetMinPrimitiveLength(), pcbIUScale.mmToIU( 0.3 ) );

    // Horizontal lines at the same angle come through too
    pour.SetHatchFillLines( HATCH_FILL_LINES::HORIZONTAL );
    settings << pour;
    settings.ExportSetting( copy );
    BOOST_CHECK( copy.GetHatchFillLines() == HATCH_FILL_LINES::HORIZONTAL );
    BOOST_CHECK( settings == ZONE_SETTINGS( settings ) );
}


BOOST_AUTO_TEST_CASE( ACutoutsOutlineDashesAreLongEnoughToSee )
{
    // The outline's own width is a hairline of one board unit, and dashes sized from it were nanometers long, so a
    // placed cutout showed no outline at all (#298). The width the dashes are sized from makes them about a millimeter.
    KIGFX::PCB_RENDER_SETTINGS settings;

    const double dash = settings.GetDashLength( POLYGON_POURS::PourCutoutDashWidth() );
    const double gap = settings.GetGapLength( POLYGON_POURS::PourCutoutDashWidth() );

    BOOST_CHECK_GT( dash, pcbIUScale.mmToIU( 0.5 ) );
    BOOST_CHECK_GT( gap, pcbIUScale.mmToIU( 0.1 ) );
    BOOST_CHECK_LT( settings.GetDashLength( 1 ), pcbIUScale.mmToIU( 0.001 ) );
}


BOOST_AUTO_TEST_CASE( TheFillStyleRoundTripsThroughAZoneAndItsSettings )
{
    using POLYGON_POURS::FillStyleOf;
    using POLYGON_POURS::POUR_FILL_STYLE;
    using POLYGON_POURS::SetFillStyle;

    BOARD         board;
    ZONE          pour( &board );
    ZONE_SETTINGS settings;

    for( POUR_FILL_STYLE style : { POUR_FILL_STYLE::HATCHED, POUR_FILL_STYLE::NONE, POUR_FILL_STYLE::SOLID } )
    {
        SetFillStyle( pour, style );
        BOOST_CHECK( FillStyleOf( pour ) == style );

        SetFillStyle( settings, style );
        BOOST_CHECK( FillStyleOf( settings ) == style );
    }
}


BOOST_AUTO_TEST_SUITE_END()

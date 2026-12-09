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
 * The DRC copper item tree and the zone fill trees kept across a commit (BOARD::DRC_TREES_EDIT).  After each edit the
 * kept tree must be the tree a full build of the edited board makes, entry for entry and in the same order, and a
 * scoped run on it must find what a batch run finds.  The edits free what they remove, as the undo list does when it
 * lets go, so that a run under AddressSanitizer catches a tree that still points at a freed item.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <algorithm>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

#include <board.h>
#include <board_commit.h>
#include <board_design_settings.h>
#include <connectivity/connectivity_data.h>
#include <drc/drc_copper_item_tree.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <drc/drc_test_provider.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_text.h>
#include <pcb_track.h>
#include <progress_reporter.h>
#include <settings/settings_manager.h>
#include <tool/tool_manager.h>
#include <zone.h>


namespace
{

/// Calls a run off as soon as it has listed the board's copper zones, which the copper tree's build then sees
class CANCEL_AFTER_ZONE_LISTS : public PROGRESS_REPORTER
{
public:
    explicit CANCEL_AFTER_ZONE_LISTS( const BOARD& aBoard ) :
            m_board( aBoard )
    {
    }

    void SetNumPhases( int ) override {}
    void AddPhases( int ) override {}
    void BeginPhase( int ) override {}
    void AdvancePhase() override {}
    void AdvancePhase( const wxString& ) override {}
    void Report( const wxString& ) override {}
    void SetCurrentProgress( double ) override {}
    void SetMaxProgress( int ) override {}
    void AdvanceProgress() override {}
    bool KeepRefreshing( bool ) override { return true; }
    void SetTitle( const wxString& ) override {}
    bool IsCancelled() const override { return !m_board.m_DRCCopperZones.empty(); }

private:
    const BOARD& m_board;
};


/// One entry of a tree, as a query meets it: the item and the box of its shape
struct TREE_ENTRY
{
    const BOARD_ITEM* parent;
    BOX2I             box;

    bool operator==( const TREE_ENTRY& aOther ) const = default;
};


std::vector<TREE_ENTRY> entriesOn( const DRC_RTREE& aTree, PCB_LAYER_ID aLayer )
{
    std::vector<TREE_ENTRY> entries;

    for( DRC_RTREE::ITEM_WITH_SHAPE* item : aTree.OnLayer( aLayer ) )
        entries.push_back( { item->parent, item->shape->BBox() } );

    return entries;
}


struct KEPT_TREES_FIXTURE
{
    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
    TOOL_MANAGER           m_toolManager;

    /// Items an edit took off the board, owned here as the undo list would own them
    std::vector<std::unique_ptr<BOARD_ITEM>> m_removed;

    int m_editsWithViolations = 0;

    DRC_ENGINE& engine() { return *m_board->GetDesignSettings().m_DRCEngine; }

    void load( const wxString& aRelativePath )
    {
        m_removed.clear();
        KI_TEST::LoadBoard( m_settingsManager, aRelativePath, m_board );
        m_toolManager.SetEnvironment( m_board.get(), nullptr, nullptr, nullptr, nullptr );
        engine().SetViolationLimit( 10000000 );
    }

    void push( BOARD_COMMIT& aCommit ) { aCommit.Push( wxT( "Edit" ), SKIP_UNDO | SKIP_TEARDROPS ); }

    void move( BOARD_ITEM* aItem, const VECTOR2I& aOffset )
    {
        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Modify( aItem );
        aItem->Move( aOffset );
        push( commit );
    }

    /// Delete @a aItem and free it at once, as an undo list that is full does
    void deleteAndFree( BOARD_ITEM* aItem )
    {
        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Remove( aItem );
        push( commit );
        delete aItem;
    }

    /// Delete @a aItem, keeping it for undo
    BOARD_ITEM* deleteForUndo( BOARD_ITEM* aItem )
    {
        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Remove( aItem );
        push( commit );
        m_removed.emplace_back( aItem );
        return aItem;
    }

    /// Put back an item deleted for undo, as undoing the delete does
    void undoDelete( BOARD_ITEM* aItem )
    {
        auto it = std::find_if( m_removed.begin(), m_removed.end(),
                                [&]( const std::unique_ptr<BOARD_ITEM>& aRemoved )
                                {
                                    return aRemoved.get() == aItem;
                                } );

        BOOST_REQUIRE( it != m_removed.end() );
        it->release();
        m_removed.erase( it );

        aItem->ClearFlags( STRUCT_DELETED | UR_TRANSIENT );

        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Add( aItem );
        push( commit );
    }

    /**
     * Swap @a aItem with @a aImage as undo and redo of a change do (PCB_BASE_EDIT_FRAME::PutDataInPreviousState()):
     * inside an edit, out of its parent, swapped, back in, then the connectivity built again.
     */
    void swapAsUndo( BOARD_ITEM* aItem, BOARD_ITEM* aImage )
    {
        BOARD::DRC_TREES_EDIT edit( m_board.get() );
        BOARD_ITEM_CONTAINER* parent = m_board.get();

        m_board->IncrementTimeStamp();

        if( aItem->GetParentFootprint() )
            parent = aItem->GetParentFootprint();

        m_board->NoteDrcTreesChange( aItem );
        parent->Remove( aItem, REMOVE_MODE::BULK );
        aItem->SwapItemData( aImage );
        parent->Add( aItem, ADD_MODE::BULK_INSERT );

        m_board->BuildConnectivity();
        m_board->IncrementTimeStamp();
    }

    /// The board's copper tree, which must have been kept
    DRC_COPPER_ITEM_TREE& keptTree()
    {
        BOOST_REQUIRE( m_board->m_CopperItemRTreeCache );
        return *m_board->m_CopperItemRTreeCache;
    }

    /// Build the trees as a scoped run does, so that the edits that follow have trees to keep
    void buildTrees()
    {
        FOOTPRINT* any = m_board->Footprints().front();
        engine().RunScopedTests( EDA_UNITS::MM, { any }, true );

        // Every zone fill tree, as a batch run builds them
        for( ZONE* zone : m_board->Zones() )
        {
            if( !zone->GetIsRuleArea() && zone->IsOnCopperLayer() && !m_board->GetCopperZoneRTree( zone ) )
            {
                engine().RunScopedTests( EDA_UNITS::MM, { zone }, true );
                break;
            }
        }

        BOOST_REQUIRE( m_board->m_CopperItemRTreeCache );
    }

    /// The kept tree must be the tree a full build of the board as it now stands makes
    void checkTreeIsFresh( const std::string& aContext )
    {
        DRC_COPPER_ITEM_TREE& kept = keptTree();
        DRC_COPPER_ITEM_TREE  fresh( kept.GetLargestClearance(), kept.GetCopperLayers() );

        BOOST_REQUIRE( fresh.BuildFrom( m_board.get(), nullptr, nullptr ) );

        BOOST_TEST_CONTEXT( aContext )
        {
            BOOST_CHECK_EQUAL( kept.size(), fresh.size() );
            BOOST_CHECK( kept.GetLargestItemClearance() == fresh.GetLargestItemClearance() );
            BOOST_CHECK_EQUAL( kept.HasBarcodes(), fresh.HasBarcodes() );

            for( PCB_LAYER_ID layer : kept.GetCopperLayers() )
            {
                std::vector<TREE_ENTRY> keptEntries = entriesOn( kept, layer );
                std::vector<TREE_ENTRY> freshEntries = entriesOn( fresh, layer );

                BOOST_CHECK_MESSAGE( keptEntries == freshEntries,
                                     "layer " << layer << ": the kept tree has " << keptEntries.size()
                                              << " entries, a fresh one " << freshEntries.size()
                                              << ", or they differ in order" );
            }

            // Every zone fill tree is of a zone still on the board
            std::set<const ZONE*> zones( m_board->Zones().begin(), m_board->Zones().end() );

            for( FOOTPRINT* footprint : m_board->Footprints() )
                zones.insert( footprint->Zones().begin(), footprint->Zones().end() );

            for( const auto& [zone, tree] : m_board->m_CopperZoneRTreeCache )
                BOOST_CHECK( zones.contains( zone ) );

            // Every footprint with covered holes kept is still on the board
            std::set<const BOARD_ITEM*> footprints( m_board->Footprints().begin(), m_board->Footprints().end() );

            for( const auto& [footprint, holes] : m_board->m_DRCCoveredHoles )
                BOOST_CHECK( footprints.contains( footprint ) );
        }
    }

    /// The violations of the providers that can take a scope, from one run: each as text and with its items' ids
    std::vector<std::pair<std::string, std::vector<KIID>>> record( const std::function<void()>& aRun )
    {
        std::vector<std::pair<std::string, std::vector<KIID>>> records;

        engine().SetViolationHandler(
                [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                     const std::function<void( PCB_MARKER* )>& )
                {
                    DRC_TEST_PROVIDER* provider = aItem->GetViolatingTest();

                    if( !provider || !provider->SupportsItemScope() )
                        return;

                    std::string text = std::to_string( aItem->GetErrorCode() );

                    for( const KIID& id : aItem->GetIDs() )
                        text += " " + id.AsStdString();

                    text += " layer " + std::to_string( aLayer ) + " at " + std::to_string( aPosition.x ) + ","
                            + std::to_string( aPosition.y ) + " " + aItem->GetErrorMessage( false ).ToStdString();
                    records.emplace_back( text, aItem->GetIDs() );
                } );

        aRun();
        engine().ClearViolationHandler();
        return records;
    }

    /**
     * A scoped run of @a aScope on the kept trees must report exactly the batch run's violations that involve the
     * scope.  The batch run builds every tree again, so the edits after it start from fresh trees.
     */
    void checkScopedEqualsBatch( const std::vector<BOARD_ITEM*>& aScope, bool aReportAllTrackErrors,
                                 const std::string& aContext )
    {
        DRC_COPPER_ITEM_TREE*    treeBeforeRun = m_board->m_CopperItemRTreeCache.get();
        std::vector<std::string> scoped;

        for( const auto& [text, ids] : record(
                     [&]()
                     {
                         engine().RunScopedTests( EDA_UNITS::MM, aScope, aReportAllTrackErrors );
                     } ) )
        {
            scoped.push_back( text );
        }

        std::sort( scoped.begin(), scoped.end() );

        // The scoped run read the kept tree; it did not build one
        BOOST_CHECK_MESSAGE( m_board->m_CopperItemRTreeCache.get() == treeBeforeRun,
                             aContext << ": the scoped run built a new copper tree" );

        DRC_ITEM_SCOPE           scope( aScope );
        std::vector<std::string> expected;

        for( const auto& [text, ids] : record(
                     [&]()
                     {
                         engine().RunTests( EDA_UNITS::MM, aReportAllTrackErrors, false );
                     } ) )
        {
            if( std::any_of( ids.begin(), ids.end(),
                             [&]( const KIID& aId )
                             {
                                 return scope.ContainsId( aId );
                             } ) )
            {
                expected.push_back( text );
            }
        }

        std::sort( expected.begin(), expected.end() );

        if( !expected.empty() )
            ++m_editsWithViolations;

        std::vector<std::string> missed;
        std::vector<std::string> extra;

        std::set_difference( expected.begin(), expected.end(), scoped.begin(), scoped.end(),
                             std::back_inserter( missed ) );
        std::set_difference( scoped.begin(), scoped.end(), expected.begin(), expected.end(),
                             std::back_inserter( extra ) );

        BOOST_TEST_CONTEXT( aContext << ": " << expected.size() << " expected, " << scoped.size() << " scoped" )
        {
            for( const std::string& violation : missed )
                BOOST_TEST_MESSAGE( "missed by the scoped run: " << violation );

            for( const std::string& violation : extra )
                BOOST_TEST_MESSAGE( "not in the batch run: " << violation );

            BOOST_CHECK( missed.empty() );
            BOOST_CHECK( extra.empty() );
        }
    }
};

} // namespace


BOOST_AUTO_TEST_SUITE( DRCKeptTrees )


// A commit keeps the copper tree it found, and brings it up to date: the same object, equal to a fresh build.
BOOST_FIXTURE_TEST_CASE( CommitKeepsAndUpdatesTheTree, KEPT_TREES_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer" );
    buildTrees();

    DRC_COPPER_ITEM_TREE* tree = m_board->m_CopperItemRTreeCache.get();
    size_t                zoneTrees = m_board->m_CopperZoneRTreeCache.size();

    move( m_board->Footprints().front(), VECTOR2I( pcbIUScale.mmToIU( 0.7 ), 0 ) );

    BOOST_CHECK( m_board->m_CopperItemRTreeCache.get() == tree );
    BOOST_CHECK_GT( tree->GetLastUpdateReindexCount(), 0u );
    BOOST_CHECK_LT( tree->GetLastUpdateReindexCount(), 10u );
    BOOST_CHECK_GT( zoneTrees, 0u );
    checkTreeIsFresh( "after a move" );

    // Markers come and go with every on-line run: the trees stay
    PCB_MARKER* marker = new PCB_MARKER( DRC_ITEM::Create( DRCE_CLEARANCE ), VECTOR2I( 0, 0 ) );
    m_board->Add( marker );
    m_board->Delete( marker );
    m_board->DeleteMARKERs();

    BOOST_CHECK( m_board->m_CopperItemRTreeCache.get() == tree );
    BOOST_CHECK_EQUAL( m_board->m_CopperZoneRTreeCache.size(), zoneTrees );
}


// Outside an edit, anything that changes the board drops the trees, as before.
BOOST_FIXTURE_TEST_CASE( OutsideAnEditTheTreesAreDropped, KEPT_TREES_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer" );

    buildTrees();
    m_board->IncrementTimeStamp();
    BOOST_CHECK( !m_board->m_CopperItemRTreeCache );
    BOOST_CHECK( m_board->m_CopperZoneRTreeCache.empty() );

    buildTrees();
    PCB_TRACK* track = m_board->Tracks().front();
    m_board->Remove( track );
    BOOST_CHECK( !m_board->m_CopperItemRTreeCache );
    m_board->Add( track );

    buildTrees();
    PCB_TRACK* added = new PCB_TRACK( m_board.get() );
    added->SetLayer( F_Cu );
    m_board->Add( added );
    BOOST_CHECK( !m_board->m_CopperItemRTreeCache );

    buildTrees();
    FOOTPRINT* footprint = m_board->Footprints().front();
    PAD*       pad = footprint->Pads().front();
    footprint->Remove( pad );
    BOOST_CHECK( !m_board->m_CopperItemRTreeCache );
    footprint->Add( pad );
}


// An edit of most of the board is followed by a full build, not an update.
BOOST_FIXTURE_TEST_CASE( LargeEditDropsTheTree, KEPT_TREES_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer" );
    buildTrees();

    {
        BOARD_COMMIT commit( &m_toolManager, true, false );

        for( PCB_TRACK* track : m_board->Tracks() )
        {
            commit.Modify( track );
            track->Move( VECTOR2I( pcbIUScale.mmToIU( 0.1 ), 0 ) );
        }

        push( commit );
    }

    BOOST_CHECK( !m_board->m_CopperItemRTreeCache );
}


// Deleted items leave every tree before they are freed: delete and free a track, a footprint, a pad of a footprint
// and a zone, and then use the trees.
BOOST_FIXTURE_TEST_CASE( DeletedItemsLeaveTheTrees, KEPT_TREES_FIXTURE )
{
    load( "../../../demos/stickhub/StickHub" );
    buildTrees();

    BOOST_REQUIRE( !m_board->Zones().empty() );

    deleteAndFree( m_board->Tracks()[m_board->Tracks().size() / 2] );
    checkTreeIsFresh( "after a track was freed" );

    deleteAndFree( m_board->Footprints().back() );
    checkTreeIsFresh( "after a footprint was freed" );

    FOOTPRINT* footprint = m_board->Footprints().front();
    deleteAndFree( footprint->Pads().back() );
    checkTreeIsFresh( "after a pad was freed" );

    ZONE* zone = nullptr;

    for( ZONE* candidate : m_board->Zones() )
    {
        if( !candidate->GetIsRuleArea() && m_board->GetCopperZoneRTree( candidate ) )
            zone = candidate;
    }

    BOOST_REQUIRE( zone );
    deleteAndFree( zone );
    checkTreeIsFresh( "after a zone was freed" );

    // A new item, maybe where a freed one was
    PCB_TRACK* track = new PCB_TRACK( m_board.get() );
    track->SetLayer( F_Cu );
    track->SetStart( m_board->Tracks().front()->GetStart() );
    track->SetEnd( m_board->Tracks().front()->GetStart() + VECTOR2I( pcbIUScale.mmToIU( 2 ), 0 ) );
    track->SetWidth( pcbIUScale.mmToIU( 0.25 ) );

    BOARD_COMMIT commit( &m_toolManager, true, false );
    commit.Add( track );
    push( commit );

    checkTreeIsFresh( "after a track was added" );
    checkScopedEqualsBatch( { track, footprint }, true, "StickHub after the deletions" );
}


// A pad or a via that removes unconnected layers flashes on a layer only where something connects to it there: a
// track that reaches it changes its shape, and the kept tree must follow though the via was not edited.
BOOST_AUTO_TEST_CASE( ConditionalFlashingFollowsAnEdit )
{
    BOARD        board;
    TOOL_MANAGER toolManager;

    toolManager.SetEnvironment( &board, nullptr, nullptr, nullptr, nullptr );
    board.SetCopperLayerCount( 4 );

    PCB_VIA* via = new PCB_VIA( &board );
    via->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 10 ) ) );
    via->SetLayerPair( F_Cu, B_Cu );
    via->SetWidth( PADSTACK::ALL_LAYERS, pcbIUScale.mmToIU( 0.8 ) );
    via->SetDrill( pcbIUScale.mmToIU( 0.4 ) );
    via->Padstack().SetUnconnectedLayerMode( UNCONNECTED_LAYER_MODE::REMOVE_ALL );
    board.Add( via );
    board.BuildConnectivity();

    DRC_COPPER_ITEM_TREE* tree = nullptr;

    {
        auto built = std::make_shared<DRC_COPPER_ITEM_TREE>( pcbIUScale.mmToIU( 0.2 ),
                                                             LSET::AllCuMask( board.GetCopperLayerCount() ) );
        BOOST_REQUIRE( built->BuildFrom( &board, nullptr, nullptr ) );
        board.m_CopperItemRTreeCache = built;
        tree = built.get();
    }

    BOX2I unflashed = entriesOn( *tree, In1_Cu ).front().box;

    PCB_TRACK* track = new PCB_TRACK( &board );
    track->SetLayer( In1_Cu );
    track->SetStart( via->GetPosition() );
    track->SetEnd( via->GetPosition() + VECTOR2I( pcbIUScale.mmToIU( 3 ), 0 ) );
    track->SetWidth( pcbIUScale.mmToIU( 0.25 ) );

    BOARD_COMMIT commit( &toolManager, true, false );
    commit.Add( track );
    commit.Push( wxT( "Route" ), SKIP_UNDO | SKIP_TEARDROPS );

    BOOST_REQUIRE( board.m_CopperItemRTreeCache.get() == tree );
    BOOST_REQUIRE( via->FlashLayer( In1_Cu ) );

    DRC_COPPER_ITEM_TREE fresh( tree->GetLargestClearance(), tree->GetCopperLayers() );
    BOOST_REQUIRE( fresh.BuildFrom( &board, nullptr, nullptr ) );

    std::vector<TREE_ENTRY> keptEntries = entriesOn( *tree, In1_Cu );
    std::vector<TREE_ENTRY> freshEntries = entriesOn( fresh, In1_Cu );

    // The via's pad on the inner layer is now larger than its hole
    BOOST_CHECK( keptEntries == freshEntries );
    BOOST_CHECK( std::any_of( keptEntries.begin(), keptEntries.end(),
                              [&]( const TREE_ENTRY& aEntry )
                              {
                                  return aEntry.parent == via && aEntry.box.GetWidth() > unflashed.GetWidth();
                              } ) );

    board.m_CopperItemRTreeCache = nullptr;
}


// Random edits on three boards: moves, deletes, undo of a delete, undo and redo of a change.  After every edit the
// kept tree is a fresh tree; after every third, a scoped run of what the three changed equals the batch run.
BOOST_FIXTURE_TEST_CASE( EditsUndoAndRedoKeepTheTreeFresh, KEPT_TREES_FIXTURE )
{
    const std::vector<std::pair<wxString, std::string>> boards = {
        { "../../../demos/pic_programmer/pic_programmer", "pic_programmer" },
        { "../../../demos/stickhub/StickHub", "StickHub" },
        { "../../../demos/royalblue54L_feather/RoyalBlue54L-Feather", "RoyalBlue54L-Feather" },
    };

    unsigned seed = 340;

    for( const auto& [path, name] : boards )
    {
        std::mt19937 random( seed++ );

        load( path );
        buildTrees();

        std::uniform_int_distribution<int> offset( pcbIUScale.mmToIU( -1.5 ), pcbIUScale.mmToIU( 1.5 ) );
        std::uniform_int_distribution<int> pickEdit( 0, 4 );

        std::vector<BOARD_ITEM*> deleted;
        std::vector<BOARD_ITEM*> scope;

        for( int edit = 0; edit < 18; ++edit )
        {
            std::uniform_int_distribution<size_t> pickFootprint( 0, m_board->Footprints().size() - 1 );
            std::uniform_int_distribution<size_t> pickTrack( 0, m_board->Tracks().size() - 1 );

            FOOTPRINT*  footprint = m_board->Footprints()[pickFootprint( random )];
            PCB_TRACK*  track = m_board->Tracks()[pickTrack( random )];
            int         kind = pickEdit( random );
            std::string what;

            if( kind == 0 )
            {
                move( footprint, VECTOR2I( offset( random ), offset( random ) ) );
                scope.push_back( footprint );
                what = "move a footprint";
            }
            else if( kind == 1 )
            {
                move( track, VECTOR2I( offset( random ), offset( random ) ) );
                scope.push_back( track );
                what = "move a track";
            }
            else if( kind == 2 )
            {
                // A deleted item is neither in a scope nor freed: undo may bring it back
                std::erase( scope, track );
                deleted.push_back( deleteForUndo( track ) );
                what = "delete a track";
            }
            else if( kind == 3 && !deleted.empty() )
            {
                BOARD_ITEM* restored = deleted.back();
                deleted.pop_back();
                undoDelete( restored );
                scope.push_back( restored );
                what = "undo a delete";
            }
            else
            {
                // Undo a rotation by swapping the image back, then redo it by swapping again
                std::unique_ptr<BOARD_ITEM> image( static_cast<BOARD_ITEM*>( footprint->Clone() ) );

                {
                    BOARD_COMMIT commit( &m_toolManager, true, false );
                    commit.Modify( footprint );
                    footprint->Rotate( footprint->GetPosition(), ANGLE_90 );
                    push( commit );
                }

                checkTreeIsFresh( name + " edit " + std::to_string( edit ) + ": rotate a footprint" );
                swapAsUndo( footprint, image.get() );
                checkTreeIsFresh( name + " edit " + std::to_string( edit ) + ": undo the rotation" );
                swapAsUndo( footprint, image.get() );
                scope.push_back( footprint );
                what = "redo the rotation";
            }

            checkTreeIsFresh( name + " edit " + std::to_string( edit ) + ": " + what );

            if( edit % 3 == 2 )
            {
                std::sort( scope.begin(), scope.end() );
                scope.erase( std::unique( scope.begin(), scope.end() ), scope.end() );

                // The batch run in it builds new trees, which the next edits keep
                checkScopedEqualsBatch( scope, edit % 2 == 0, name + " edits to " + std::to_string( edit ) );
                scope.clear();
            }
        }
    }

    BOOST_TEST_MESSAGE( m_editsWithViolations << " checked scopes with violations" );
    BOOST_CHECK_GE( m_editsWithViolations, 3 );
}


// The pads whose copper covers an unplated hole are kept with the tree, a footprint's at a time: an edit of the
// footprint drops its entry, anything that drops the tree drops them all, and the run that follows makes them again.
// The nets are read when a run starts, so that a net changed in place needs no edit to be seen.
BOOST_FIXTURE_TEST_CASE( CoveredHolesAreKeptWithTheTreeAndFollowEdits, KEPT_TREES_FIXTURE )
{
    load( "npth_own_copper/npth_own_copper" );

    FOOTPRINT* ringed = m_board->FindFootprintByReference( wxS( "H1" ) );
    FOOTPRINT* bottomOnly = m_board->FindFootprintByReference( wxS( "H4" ) );

    BOOST_REQUIRE( ringed && bottomOnly );

    auto coveredBy = [&]( const FOOTPRINT* aFootprint ) -> const std::vector<BOARD::DRC_COVERED_HOLE>*
    {
        auto it = m_board->m_DRCCoveredHoles.find( aFootprint );
        return it == m_board->m_DRCCoveredHoles.end() ? nullptr : &it->second;
    };

    for( bool reportAllTrackErrors : { true, false } )
    {
        std::string context = reportAllTrackErrors ? "all track errors" : "first error per track";

        // A run of one footprint keeps the holes of every footprint, not only of the ones it reaches
        engine().RunScopedTests( EDA_UNITS::MM, { m_board->Footprints().front() }, reportAllTrackErrors );

        BOOST_REQUIRE_MESSAGE( coveredBy( ringed ), context << ": H1's holes are not kept" );
        BOOST_CHECK_MESSAGE( !coveredBy( ringed )->empty(), context << ": H1's hole is covered by its rings" );
        BOOST_CHECK_MESSAGE( coveredBy( bottomOnly ), context << ": H4's holes are not kept" );

        size_t keptFootprints = m_board->m_DRCCoveredHoles.size();
        checkTreeIsFresh( context + ": before an edit" );

        // An edit of H1 drops H1's entry and no other
        move( ringed, VECTOR2I( pcbIUScale.mmToIU( 0.3 ), 0 ) );

        BOOST_CHECK_MESSAGE( !coveredBy( ringed ), context << ": H1's entry survived an edit of H1" );
        BOOST_CHECK_MESSAGE( coveredBy( bottomOnly ), context << ": H4's entry went with H1's" );
        BOOST_CHECK_EQUAL( m_board->m_DRCCoveredHoles.size(), keptFootprints - 1 );

        checkScopedEqualsBatch( { ringed }, reportAllTrackErrors, context + ": after moving H1" );
        checkScopedEqualsBatch( { bottomOnly }, reportAllTrackErrors, context + ": H4 after moving H1" );

        // A net changed in place, with no edit reported: the run reads it again
        buildTrees();

        for( PAD* pad : ringed->Pads() )
        {
            if( pad->GetAttribute() != PAD_ATTRIB::NPTH )
                pad->SetNetCode( 0 );
        }

        checkScopedEqualsBatch( { ringed }, reportAllTrackErrors, context + ": H1's rings lost their net" );

        // What drops the trees drops the holes
        buildTrees();
        BOOST_CHECK( !m_board->m_DRCCoveredHoles.empty() );
        m_board->IncrementTimeStamp();
        BOOST_CHECK_MESSAGE( m_board->m_DRCCoveredHoles.empty(), context << ": the holes outlived the trees" );

        load( "npth_own_copper/npth_own_copper" );
        ringed = m_board->FindFootprintByReference( wxS( "H1" ) );
        bottomOnly = m_board->FindFootprintByReference( wxS( "H4" ) );
    }
}


// A run called off while it builds the copper tree has listed the zones and filled no cache.  The next change to the
// board must still empty those lists, or the edit frees a zone they hold and the next run reads it.
BOOST_FIXTURE_TEST_CASE( ACanceledRunLeavesNoZoneListsBehind, KEPT_TREES_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer" );
    buildTrees();

    // A larger clearance than the kept tree was built with, so the next run builds the tree again
    {
        BOARD::DRC_TREES_EDIT  edit( m_board.get() );
        BOARD_DESIGN_SETTINGS& settings = m_board->GetDesignSettings();

        settings.m_MinClearance = m_board->m_CopperItemRTreeCache->GetLargestClearance() + pcbIUScale.mmToIU( 0.1 );
        m_board->IncrementTimeStamp();
    }

    CANCEL_AFTER_ZONE_LISTS reporter( *m_board );
    engine().SetProgressReporter( &reporter );
    engine().RunScopedTests( EDA_UNITS::MM, { m_board->Footprints().front() }, true );
    engine().SetProgressReporter( nullptr );

    BOOST_REQUIRE( !m_board->m_DRCCopperZones.empty() );
    BOOST_REQUIRE( !m_board->m_CopperItemRTreeCache );

    ZONE* listed = m_board->m_DRCCopperZones.front();

    // The change, as the on-line check board's copy of a commit begins it
    {
        BOARD::DRC_TREES_EDIT edit( m_board.get() );
        m_board->IncrementTimeStamp();
    }

    BOOST_CHECK( m_board->m_DRCZones.empty() );
    BOOST_CHECK( m_board->m_DRCCopperZones.empty() );
    BOOST_CHECK( m_board->m_DRCCopperZonesByLayer.empty() );
    BOOST_CHECK_EQUAL( m_board->m_DRCMaxClearance, 0 );

    // Freeing a zone the canceled run listed leaves the next run nothing stale to read
    BOOST_REQUIRE( m_board->m_DRCCopperZones.empty() );
    deleteAndFree( listed );
    buildTrees();
    checkScopedEqualsBatch( { m_board->Footprints().front() }, true, "after a canceled run and a freed zone" );
}


BOOST_AUTO_TEST_SUITE_END()

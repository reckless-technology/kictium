/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

/**
 * The check board (DRC_CHECK_BOARD): a private copy of a board, built once and then kept equal to the board by each
 * commit's changes.  A copy that silently differs from the board gives wrong markers and nothing else shows it, so
 * after the copy is built and after every edit of a varied sequence, on several boards, the two are compared:
 *
 * - every item formats identically (the whole board written as a file, items, fills, nets, layers and setup);
 * - the settings a check reads compare equal: design settings with the stackup, net classes, component class
 *   assignments, tuning profiles, text variables, layers;
 * - per item, what is not in the file: each footprint's component class, each text's shown text, each net's class;
 * - a full DRC of the copy, by its own engine, reports exactly what a full DRC of the board reports: the same rules,
 *   items by KIID, positions, layers, messages and severities (but for solder mask bridges, which depend on thread
 *   timing, #468, and missing connections, compared by position);
 * - the copy's kept DRC trees are what a fresh build of the copy makes.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcbnew_utils/board_test_utils.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#if defined( __GLIBC__ )
#include <malloc.h>
#endif

#include <wx/filefn.h>
#include <wx/filename.h>

#include <board.h>
#include <board_commit.h>
#include <board_design_settings.h>
#include <component_classes/component_class.h>
#include <connectivity/connectivity_data.h>
#include <drc/drc_check_board.h>
#include <drc/drc_copper_item_tree.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_group.h>
#include <pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <pcb_track.h>
#include <project.h>
#include <project/component_class_settings.h>
#include <project/net_settings.h>
#include <project/project_file.h>
#include <project/tuning_profiles.h>
#include <richio.h>
#include <settings/settings_manager.h>
#include <tool/tool_manager.h>
#include <zone.h>
#include <zone.h>
#include <zone_filler.h>


namespace
{

using CLOCK = std::chrono::steady_clock;


double msSince( CLOCK::time_point aStart )
{
    return std::chrono::duration<double, std::milli>( CLOCK::now() - aStart ).count();
}


/// Heap bytes in use, which unlike the resident size does not count pages the allocator keeps after a free
double heapMegabytes()
{
#if defined( __GLIBC__ )
    struct mallinfo2 info = mallinfo2();
    return static_cast<double>( info.uordblks + info.hblkhd ) / ( 1024.0 * 1024.0 );
#else
    return 0.0;
#endif
}


/// What a board listener hears of each commit, as the editor will hand it to the check board
struct CHANGE_RECORDER : public BOARD_LISTENER
{
    std::vector<BOARD_ITEM*> m_added;
    std::vector<BOARD_ITEM*> m_removed;
    std::vector<BOARD_ITEM*> m_changed;

    void OnBoardCompositeUpdate( BOARD&, std::vector<BOARD_ITEM*>& aAdded, std::vector<BOARD_ITEM*>& aRemoved,
                                 std::vector<BOARD_ITEM*>& aChanged ) override
    {
        m_added.insert( m_added.end(), aAdded.begin(), aAdded.end() );
        m_removed.insert( m_removed.end(), aRemoved.begin(), aRemoved.end() );
        m_changed.insert( m_changed.end(), aChanged.begin(), aChanged.end() );
    }

    void Clear()
    {
        m_added.clear();
        m_removed.clear();
        m_changed.clear();
    }
};


/// The board as a file would hold it: deterministic, items sorted, fills and nets included
std::vector<std::string> formatBoard( const BOARD& aBoard )
{
    STRING_FORMATTER   formatter;
    PCB_IO_KICAD_SEXPR io;

    io.SetOutputFormatter( &formatter );
    io.Format( &aBoard );

    // One line for each top-level item and each section of the header: the writer puts no line breaks in
    const std::string&       text = formatter.GetString();
    std::vector<std::string> lines;
    std::string              line;
    int                      depth = 0;
    bool                     quoted = false;

    for( size_t ii = 0; ii < text.size(); ++ii )
    {
        char c = text[ii];

        if( quoted )
        {
            if( c == '\\' && ii + 1 < text.size() )
            {
                line += c;
                c = text[++ii];
            }
            else if( c == '"' )
            {
                quoted = false;
            }
        }
        else if( c == '"' )
        {
            quoted = true;
        }
        else if( c == '(' )
        {
            if( depth <= 2 && !line.empty() )
            {
                lines.push_back( line );
                line.clear();
            }

            ++depth;
        }
        else if( c == ')' )
        {
            --depth;
        }

        if( c != '\n' )
            line += c;
    }

    lines.push_back( line );
    return lines;
}


/// What a check reads that the file does not hold: per footprint, per text and per net
std::vector<std::string> describeOutsideTheFile( BOARD& aBoard )
{
    std::vector<std::string> lines;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        lines.push_back( "class " + footprint->m_Uuid.AsStdString() + " "
                         + footprint->GetComponentClassAsString().ToStdString() );
    }

    auto describeText = [&]( BOARD_ITEM* aItem )
    {
        wxString shown;

        if( PCB_TEXT* text = dynamic_cast<PCB_TEXT*>( aItem ) )
            shown = text->GetShownText( FOR_ERC_DRC );
        else if( PCB_TEXTBOX* textBox = dynamic_cast<PCB_TEXTBOX*>( aItem ) )
            shown = textBox->GetShownText( FOR_ERC_DRC );
        else
            return;

        lines.push_back( "text " + aItem->m_Uuid.AsStdString() + " " + shown.ToStdString() );
    };

    for( BOARD_ITEM* drawing : aBoard.Drawings() )
    {
        describeText( drawing );
        drawing->RunOnChildren( describeText, RECURSE_MODE::RECURSE );
    }

    for( FOOTPRINT* footprint : aBoard.Footprints() )
        footprint->RunOnChildren( describeText, RECURSE_MODE::RECURSE );

    for( NETINFO_ITEM* net : aBoard.GetNetInfo() )
    {
        const NETCLASS* netclass = net->GetNetClass();
        std::string     line = "net " + net->GetNetname().ToStdString() + " code " + std::to_string( net->GetNetCode() )
                               + " chain " + net->GetNetChain().ToStdString() + " current "
                               + std::to_string( net->IsCurrent() );

        if( netclass )
        {
            line += " class " + netclass->GetName().ToStdString() + " clearance "
                    + std::to_string( netclass->GetClearance() ) + " width "
                    + std::to_string( netclass->GetTrackWidth() );
        }

        for( int ii : { 0, 1 } )
        {
            line += " terminal " + net->GetTerminalPadUuid( ii ).AsStdString();

            if( PAD* pad = net->GetTerminalPad( ii ) )
                line += " resolved " + pad->m_Uuid.AsStdString();
        }

        lines.push_back( line );
    }

    lines.push_back( "unconnected " + std::to_string( aBoard.GetConnectivity()->GetUnconnectedCount( false ) ) );

    for( const auto& [layer, descr] : aBoard.GetLayerDescrs() )
    {
        lines.push_back( "layer " + std::to_string( layer ) + " " + descr.m_name.ToStdString() + " "
                         + descr.m_userName.ToStdString() + " " + std::to_string( descr.m_type ) + " "
                         + std::to_string( descr.m_opposite ) );
    }

    lines.push_back( "enabled " + aBoard.GetEnabledLayers().FmtHex() );
    lines.push_back( "visible " + aBoard.GetVisibleLayers().FmtHex() );

    if( PROJECT* project = aBoard.GetProject() )
    {
        lines.push_back( "project " + project->GetProjectName().ToStdString() );

        for( const auto& [name, value] : project->GetTextVars() )
            lines.push_back( "variable " + name.ToStdString() + " " + value.ToStdString() );
    }

    std::sort( lines.begin(), lines.end() );
    return lines;
}


/// Every violation of a full DRC run, as text: code, rule, severity, layer, position, items in order, message
std::vector<std::string> runFullDrc( BOARD& aBoard, DRC_ENGINE& aEngine )
{
    std::vector<std::string> violations;
    BOARD_DESIGN_SETTINGS&   settings = aBoard.GetDesignSettings();

    aEngine.SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                 const std::function<void( PCB_MARKER* )>& )
            {
                // Which solder mask bridges are found depends on thread timing and addresses, on one board as on
                // two (#468)
                if( aItem->GetErrorCode() == DRCE_SOLDERMASK_BRIDGE )
                    return;

                const DRC_RULE* rule = aItem->GetViolatingRule();
                SEVERITY        severity = rule ? rule->m_Severity : settings.GetSeverity( aItem->GetErrorCode() );
                std::string     text = std::to_string( aItem->GetErrorCode() );

                text += " rule '" + ( rule ? rule->m_Name.ToStdString() : std::string() ) + "'";
                text += " severity " + std::to_string( static_cast<int>( severity ) );
                text += " layer " + std::to_string( aLayer );
                text += " at " + std::to_string( aPosition.x ) + "," + std::to_string( aPosition.y );

                // The board itself names either end of the same missing connection from one run to the next, so a
                // missing connection is compared by where it is
                if( aItem->GetErrorCode() != DRCE_UNCONNECTED_ITEMS )
                {
                    for( const KIID& id : aItem->GetIDs() )
                        text += " " + id.AsStdString();
                }

                text += " " + aItem->GetErrorMessage( false ).ToStdString();
                violations.push_back( text );
            } );

    aEngine.RunTests( EDA_UNITS::MM, true, false );
    aEngine.ClearViolationHandler();

    std::sort( violations.begin(), violations.end() );
    return violations;
}


/// Report what is in one list and not the other, at most a few of each, and whether the two are equal
bool reportDifference( const std::string& aWhat, const std::vector<std::string>& aBoard,
                       const std::vector<std::string>& aCopy )
{
    if( aBoard == aCopy )
        return true;

    std::vector<std::string> sortedBoard = aBoard;
    std::vector<std::string> sortedCopy = aCopy;
    std::vector<std::string> onlyBoard;
    std::vector<std::string> onlyCopy;

    std::sort( sortedBoard.begin(), sortedBoard.end() );
    std::sort( sortedCopy.begin(), sortedCopy.end() );
    std::set_difference( sortedBoard.begin(), sortedBoard.end(), sortedCopy.begin(), sortedCopy.end(),
                         std::back_inserter( onlyBoard ) );
    std::set_difference( sortedCopy.begin(), sortedCopy.end(), sortedBoard.begin(), sortedBoard.end(),
                         std::back_inserter( onlyCopy ) );

    BOOST_TEST_MESSAGE( aWhat << ": " << aBoard.size() << " on the board, " << aCopy.size() << " on the copy, "
                              << onlyBoard.size() << " only on the board, " << onlyCopy.size() << " only on the copy" );

    for( size_t ii = 0; ii < std::min<size_t>( onlyBoard.size(), 8 ); ++ii )
    {
        size_t at = 0;

        if( ii < onlyCopy.size() )
        {
            while( at < onlyBoard[ii].size() && at < onlyCopy[ii].size() && onlyBoard[ii][at] == onlyCopy[ii][at] )
                ++at;
        }

        size_t from = at > 150 ? at - 150 : 0;

        BOOST_TEST_MESSAGE( "  board only: " << onlyBoard[ii].substr( from, 400 ) );

        if( ii < onlyCopy.size() )
            BOOST_TEST_MESSAGE( "  copy only:  " << onlyCopy[ii].substr( from, 400 ) );
    }

    for( size_t ii = onlyBoard.size(); ii < std::min<size_t>( onlyCopy.size(), 8 ); ++ii )
        BOOST_TEST_MESSAGE( "  copy only:  " << onlyCopy[ii].substr( 0, 400 ) );

    // Same lines in another order
    if( onlyBoard.empty() && onlyCopy.empty() )
        BOOST_TEST_MESSAGE( "  the same lines in another order" );

    return false;
}


struct ENTRY_OF_TREE
{
    KIID  parent;
    BOX2I box;

    bool operator==( const ENTRY_OF_TREE& aOther ) const = default;
};


struct CHECK_BOARD_FIXTURE
{
    SETTINGS_MANAGER                         m_settingsManager;
    std::unique_ptr<BOARD>                   m_board;
    TOOL_MANAGER                             m_toolManager;
    CHANGE_RECORDER                          m_recorder;
    std::unique_ptr<DRC_CHECK_BOARD>         m_check;
    wxFileName                               m_rulesPath;
    std::vector<std::unique_ptr<BOARD_ITEM>> m_removed;
    std::vector<wxFileName>                  m_tempFiles;
    int                                      m_comparisons = 0;
    int                                      m_keptTreesChecked = 0;
    size_t                                   m_violationsCompared = 0;

    ~CHECK_BOARD_FIXTURE()
    {
        m_check.reset();

        if( m_board )
            m_board->RemoveListener( &m_recorder );

        for( const wxFileName& file : m_tempFiles )
            wxRemoveFile( file.GetFullPath() );
    }

    DRC_ENGINE& engine() { return *m_board->GetDesignSettings().m_DRCEngine; }

    void load( const wxString& aRelativePath )
    {
        m_check.reset();

        if( m_board )
            m_board->RemoveListener( &m_recorder );

        m_removed.clear();
        KI_TEST::LoadBoard( m_settingsManager, aRelativePath, m_board );
        m_toolManager.SetEnvironment( m_board.get(), nullptr, nullptr, nullptr, nullptr );
        m_board->AddListener( &m_recorder );

        m_rulesPath = wxFileName( KI_TEST::GetPcbnewTestDataDir() + aRelativePath.ToStdString() + ".kicad_dru" );

        if( !m_rulesPath.FileExists() )
            m_rulesPath = wxFileName();

        engine().SetViolationLimit( 10000000 );
    }

    /// Build the check board and report what it cost
    void build( const std::string& aName )
    {
        double heapBefore = heapMegabytes();

        CLOCK::time_point start = CLOCK::now();
        auto              settings = DRC_CHECK_BOARD_SETTINGS::Capture( *m_board, m_rulesPath );
        double            settingsMs = msSince( start );

        start = CLOCK::now();
        auto   items = DRC_CHECK_BOARD_CHANGES::CaptureAll( *m_board );
        double itemsMs = msSince( start );

        start = CLOCK::now();
        m_check = std::make_unique<DRC_CHECK_BOARD>( std::move( settings ), std::move( items ) );
        double buildMs = msSince( start );

        m_check->GetEngine().SetViolationLimit( 10000000 );

        BOOST_TEST_MESSAGE( aName << ": the check board took " << settingsMs << " ms to capture the settings, "
                                  << itemsMs << " ms to copy the items and " << buildMs
                                  << " ms to build; the heap grew by " << heapMegabytes() - heapBefore << " MB" );
    }

    void push( BOARD_COMMIT& aCommit, int aFlags = 0 )
    {
        aCommit.Push( wxT( "Edit" ), SKIP_UNDO | SKIP_TEARDROPS | aFlags );
    }

    /// Hand what the listener heard to the check board, then free what the edit removed for good
    void sync( const std::string& aContext )
    {
        CLOCK::time_point start = CLOCK::now();
        auto   changes = DRC_CHECK_BOARD_CHANGES::Capture( *m_board, m_recorder.m_added, m_recorder.m_removed,
                                                           m_recorder.m_changed );
        double captureMs = msSince( start );
        size_t items = changes->ItemCount();

        start = CLOCK::now();
        m_check->Apply( std::move( changes ) );
        double applyMs = msSince( start );

        BOOST_TEST_MESSAGE( aContext << ": captured " << items << " items in " << captureMs << " ms, applied in "
                                     << applyMs << " ms" );
        m_recorder.Clear();
    }

    BOARD_ITEM* deleteForUndo( BOARD_ITEM* aItem )
    {
        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Remove( aItem );
        push( commit );
        m_removed.emplace_back( aItem );
        return aItem;
    }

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

    /// Swap @a aItem with @a aImage as undo and redo do (PCB_BASE_EDIT_FRAME::PutDataInPreviousState()), and tell
    /// the listeners as they do
    void swapAsUndo( BOARD_ITEM* aItem, BOARD_ITEM* aImage )
    {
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

        std::vector<BOARD_ITEM*> none;
        std::vector<BOARD_ITEM*> changed = { aItem };
        m_board->OnItemsCompositeUpdate( none, none, changed );
    }

    /// The copy's kept copper tree, if it has one, must be the tree a fresh build of the copy makes
    void checkCopyTreeIsFresh( const std::string& aContext )
    {
        BOARD* copy = m_check->GetBoard();

        if( !copy->m_CopperItemRTreeCache )
            return;

        ++m_keptTreesChecked;

        DRC_COPPER_ITEM_TREE& kept = *copy->m_CopperItemRTreeCache;
        DRC_COPPER_ITEM_TREE  fresh( kept.GetLargestClearance(), kept.GetCopperLayers() );

        BOOST_REQUIRE( fresh.BuildFrom( copy, nullptr, nullptr ) );

        auto entries = []( const DRC_RTREE& aTree, PCB_LAYER_ID aLayer )
        {
            std::vector<ENTRY_OF_TREE> list;

            for( DRC_RTREE::ITEM_WITH_SHAPE* item : aTree.OnLayer( aLayer ) )
                list.push_back( { item->parent->m_Uuid, item->shape->BBox() } );

            return list;
        };

        BOOST_TEST_CONTEXT( aContext )
        {
            BOOST_CHECK_EQUAL( kept.size(), fresh.size() );

            for( PCB_LAYER_ID layer : kept.GetCopperLayers() )
                BOOST_CHECK_MESSAGE( entries( kept, layer ) == entries( fresh, layer ), "layer " << layer );
        }
    }

    /// The copy must equal the board in everything a check reads, and a full DRC of each must agree
    void compare( const std::string& aContext, bool aRunDrc = true )
    {
        BOARD* copy = m_check->GetBoard();

        BOOST_TEST_CONTEXT( aContext )
        {
            checkCopyTreeIsFresh( aContext );

            BOOST_CHECK_MESSAGE(
                    reportDifference( aContext + ": the file", formatBoard( *m_board ), formatBoard( *copy ) ),
                    "the copy does not format as the board does" );

            BOOST_CHECK_MESSAGE( reportDifference( aContext + ": outside the file", describeOutsideTheFile( *m_board ),
                                                   describeOutsideTheFile( *copy ) ),
                                 "the copy differs from the board outside the file" );

            BOARD_DESIGN_SETTINGS& boardSettings = m_board->GetDesignSettings();
            BOARD_DESIGN_SETTINGS& copySettings = copy->GetDesignSettings();

            BOOST_CHECK_MESSAGE( boardSettings == copySettings, "the design settings differ" );
            BOOST_CHECK_MESSAGE( *boardSettings.m_NetSettings == *copySettings.m_NetSettings,
                                 "the net settings differ" );
            BOOST_CHECK( copySettings.m_NetSettings != boardSettings.m_NetSettings );
            BOOST_CHECK( copySettings.m_DRCEngine.get() == &m_check->GetEngine() );
            BOOST_CHECK( copy->GetProject() != m_board->GetProject() );
            BOOST_CHECK( copy->GetProperties() == m_board->GetProperties() );
            BOOST_CHECK( copy->GetTitleBlock().GetTitle() == m_board->GetTitleBlock().GetTitle() );

            if( PROJECT* project = m_board->GetProject() )
            {
                PROJECT_FILE& boardProject = project->GetProjectFile();
                PROJECT_FILE& copyProject = copy->GetProject()->GetProjectFile();

                BOOST_CHECK_MESSAGE( *boardProject.ComponentClassSettings() == *copyProject.ComponentClassSettings(),
                                     "the component class assignments differ" );
                BOOST_CHECK_MESSAGE( *boardProject.TuningProfileParameters() == *copyProject.TuningProfileParameters(),
                                     "the tuning profiles differ" );
            }

            if( aRunDrc )
            {
                // The board's engine reads the rules again first, as a batch run does (DRC_TOOL::RunBatch): its
                // implicit rules are made from the keepout areas the board has now
                engine().InitEngine( m_rulesPath );

                CLOCK::time_point        start = CLOCK::now();
                std::vector<std::string> onBoard = runFullDrc( *m_board, engine() );
                double                   boardMs = msSince( start );

                start = CLOCK::now();
                std::vector<std::string> onCopy = runFullDrc( *copy, m_check->GetEngine() );
                double                   copyMs = msSince( start );

                BOOST_TEST_MESSAGE( aContext << ": full DRC found " << onBoard.size() << " on the board in " << boardMs
                                             << " ms, " << onCopy.size() << " on the copy in " << copyMs << " ms" );

                BOOST_CHECK_MESSAGE( reportDifference( aContext + ": the violations", onBoard, onCopy ),
                                     "a full DRC of the copy differs from one of the board" );

                m_violationsCompared += onBoard.size();
            }

            ++m_comparisons;
        }
    }

    /// Write a rules file: the board's own rules, if any, and one more
    wxFileName writeRules( const wxString& aExtraRule )
    {
        wxString text;

        if( m_rulesPath.FileExists() )
        {
            std::ifstream     in( m_rulesPath.GetFullPath().ToStdString() );
            std::stringstream buffer;

            buffer << in.rdbuf();
            text = wxString::FromUTF8( buffer.str() );
        }
        else
        {
            text = wxS( "(version 1)\n" );
        }

        text += aExtraRule + wxS( "\n" );

        wxFileName path( wxFileName::CreateTempFileName( wxS( "check_board" ) ) );
        m_tempFiles.push_back( path );
        path.SetExt( wxS( "kicad_dru" ) );
        m_tempFiles.push_back( path );

        std::ofstream out( path.GetFullPath().ToStdString() );
        out << text.ToStdString();
        return path;
    }

    /// The first footprint with a keepout area, which the engine makes an implicit rule of, or null
    FOOTPRINT* footprintWithKeepout()
    {
        for( FOOTPRINT* footprint : m_board->Footprints() )
        {
            for( ZONE* zone : footprint->Zones() )
            {
                if( zone->GetIsRuleArea() && zone->HasKeepoutParametersSet() )
                    return footprint;
            }
        }

        return nullptr;
    }

    /**
     * The editor's kinds of edit, each followed by the check board taking it.  With @a aCompareEveryEdit each is
     * followed by a comparison too, a full DRC of both included; without, the caller compares once at the end.
     * @a aChangeRules ends each round with the rule changes, each compared.
     */
    void runEditSequence( const std::string& aName, unsigned aSeed, int aRounds, bool aCompareEveryEdit,
                          bool aChangeRules = true )
    {
        std::mt19937                       random( aSeed );
        std::uniform_int_distribution<int> offset( pcbIUScale.mmToIU( -1.5 ), pcbIUScale.mmToIU( 1.5 ) );
        std::vector<BOARD_ITEM*>           deleted;
        int                                edit = 0;

        auto pick = [&]( auto& aContainer )
        {
            std::uniform_int_distribution<size_t> index( 0, aContainer.size() - 1 );
            return aContainer[index( random )];
        };

        auto pickFootprintWithNets = [&]() -> FOOTPRINT*
        {
            for( int attempt = 0; attempt < 200; ++attempt )
            {
                FOOTPRINT* footprint = pick( m_board->Footprints() );
                int        withNet = 0;

                for( PAD* pad : footprint->Pads() )
                    withNet += pad->GetNetCode() > 0;

                if( withNet >= 1 && footprint->Pads().size() >= 2 )
                    return footprint;
            }

            return m_board->Footprints().front();
        };

        auto done = [&]( const std::string& aWhat )
        {
            std::string context = aName + " edit " + std::to_string( edit++ ) + ": " + aWhat;
            sync( context );

            if( aCompareEveryEdit )
                compare( context );
        };

        for( int round = 0; round < aRounds; ++round )
        {
            // Move a footprint
            {
                FOOTPRINT*   footprint = pickFootprintWithNets();
                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Modify( footprint );
                footprint->Move( VECTOR2I( offset( random ), offset( random ) ) );
                push( commit );
                done( "move a footprint" );
            }

            // Move a track
            {
                PCB_TRACK*   track = pick( m_board->Tracks() );
                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Modify( track );
                track->Move( VECTOR2I( offset( random ), offset( random ) ) );
                push( commit );
                done( "move a track" );
            }

            // Rotate a footprint, then undo and redo the rotation
            {
                FOOTPRINT*                  footprint = pickFootprintWithNets();
                std::unique_ptr<BOARD_ITEM> image( static_cast<BOARD_ITEM*>( footprint->Clone() ) );

                {
                    BOARD_COMMIT commit( &m_toolManager, true, false );
                    commit.Modify( footprint );
                    footprint->Rotate( footprint->GetPosition(), ANGLE_90 );
                    push( commit );
                }

                done( "rotate a footprint" );
                swapAsUndo( footprint, image.get() );
                done( "undo the rotation" );
                swapAsUndo( footprint, image.get() );
                done( "redo the rotation" );
            }

            // Flip a footprint to the other side
            {
                FOOTPRINT*   footprint = pickFootprintWithNets();
                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Modify( footprint );
                footprint->Flip( footprint->GetPosition(), FLIP_DIRECTION::LEFT_RIGHT );
                push( commit );
                done( "flip a footprint" );
            }

            // Delete a track and a footprint, then undo the footprint's delete
            {
                deleted.push_back( deleteForUndo( pick( m_board->Tracks() ) ) );
                done( "delete a track" );

                FOOTPRINT* footprint = pickFootprintWithNets();
                deleteForUndo( footprint );
                done( "delete a footprint" );
                undoDelete( footprint );
                done( "undo the delete of a footprint" );
            }

            // Add a track beside one, on its net, and a copy of a footprint with new ids
            {
                PCB_TRACK* existing = nullptr;

                for( int attempt = 0; attempt < 200 && !existing; ++attempt )
                {
                    PCB_TRACK* candidate = pick( m_board->Tracks() );

                    if( candidate->Type() == PCB_TRACE_T )
                        existing = candidate;
                }

                BOOST_REQUIRE( existing );

                PCB_TRACK* track = new PCB_TRACK( m_board.get() );
                track->SetLayer( existing->GetLayer() );
                track->SetNet( existing->GetNet() );
                track->SetWidth( existing->GetWidth() );
                track->SetStart( existing->GetStart() );
                track->SetEnd( existing->GetStart() + VECTOR2I( offset( random ), offset( random ) ) );

                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Add( track );
                push( commit );
                done( "add a track" );

                FOOTPRINT* original = pickFootprintWithNets();
                FOOTPRINT* duplicate = static_cast<FOOTPRINT*>( original->Duplicate( IGNORE_PARENT_GROUP ) );
                duplicate->Move( VECTOR2I( pcbIUScale.mmToIU( 2 ), pcbIUScale.mmToIU( 2 ) ) );

                BOARD_COMMIT addCommit( &m_toolManager, true, false );
                addCommit.Add( duplicate );
                push( addCommit );
                done( "add a copy of a footprint" );
            }

            // Change nets: a pad onto another net, and a track onto a net the board did not have
            {
                FOOTPRINT* footprint = pickFootprintWithNets();
                PAD*       pad = nullptr;

                for( PAD* candidate : footprint->Pads() )
                {
                    if( candidate->GetNetCode() > 0 )
                        pad = candidate;
                }

                BOOST_REQUIRE( pad );

                NETINFO_ITEM* other = nullptr;

                for( NETINFO_ITEM* net : m_board->GetNetInfo() )
                {
                    if( !other && net->GetNetCode() > 0 && net->GetNetCode() != pad->GetNetCode() )
                        other = net;
                }

                BOOST_REQUIRE( other );

                {
                    BOARD_COMMIT commit( &m_toolManager, true, false );
                    commit.Modify( footprint );
                    pad->SetNet( other );
                    push( commit );
                }

                done( "move a pad onto another net" );

                NETINFO_ITEM* net =
                        new NETINFO_ITEM( m_board.get(), wxString::Format( wxS( "/K4_NET_%d_%d" ), aSeed, round ) );
                PCB_TRACK* track = pick( m_board->Tracks() );

                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Add( net );
                commit.Modify( track );
                track->SetNet( net );
                push( commit );
                done( "put a track on a new net" );
            }

            // Group a footprint and a track, then move the footprint in its group
            {
                FOOTPRINT* footprint = pickFootprintWithNets();
                PCB_TRACK* track = pick( m_board->Tracks() );

                if( !footprint->GetParentGroup() && !track->GetParentGroup() )
                {
                    PCB_GROUP* group = new PCB_GROUP( m_board.get() );
                    group->SetName( wxString::Format( wxS( "K4 group %d" ), round ) );

                    BOARD_COMMIT commit( &m_toolManager, true, false );
                    commit.Add( group );
                    commit.Modify( footprint );
                    commit.Modify( track );
                    group->AddItem( footprint );
                    group->AddItem( track );
                    push( commit );
                    done( "group a footprint and a track" );

                    BOARD_COMMIT moveCommit( &m_toolManager, true, false );
                    moveCommit.Modify( footprint );
                    footprint->Move( VECTOR2I( pcbIUScale.mmToIU( 0.5 ), 0 ) );
                    push( moveCommit );
                    done( "move a grouped footprint" );
                }
            }

            // Refill the zones near a footprint just moved
            {
                FOOTPRINT*   footprint = pickFootprintWithNets();
                BOX2I        area = footprint->GetBoundingBox();
                BOARD_COMMIT moveCommit( &m_toolManager, true, false );

                moveCommit.Modify( footprint );
                footprint->Move( VECTOR2I( offset( random ), offset( random ) ) );
                push( moveCommit );
                done( "move a footprint before a refill" );

                area.Merge( footprint->GetBoundingBox() );

                std::vector<ZONE*> zones;

                for( ZONE* zone : m_board->Zones() )
                {
                    if( !zone->GetIsRuleArea() && zone->IsOnCopperLayer() && zone->GetBoundingBox().Intersects( area )
                        && zones.size() < 3 )
                    {
                        zones.push_back( zone );
                    }
                }

                if( !zones.empty() )
                {
                    BOARD_COMMIT fillCommit( &m_toolManager, true, false );
                    ZONE_FILLER  filler( m_board.get(), &fillCommit );

                    // As the zone fill tool does: no connectivity in the commit, then the whole connectivity again
                    BOOST_REQUIRE( filler.Fill( zones ) );
                    push( fillCommit, ZONE_FILL_OP | SKIP_CONNECTIVITY );
                    m_board->BuildConnectivity();
                    done( "refill " + std::to_string( zones.size() ) + " zones" );
                }
            }

            // Edit what the engine's implicit keepout rules are made from: a footprint with a keepout area moved,
            // flipped, deleted and put back, and copied, then a keepout area of the board's own added, moved and
            // deleted.  Each adds, replaces or takes off an area the check board's rules were made from.
            if( FOOTPRINT* footprint = footprintWithKeepout() )
            {
                {
                    BOARD_COMMIT commit( &m_toolManager, true, false );
                    commit.Modify( footprint );
                    footprint->Move( VECTOR2I( pcbIUScale.mmToIU( 0.5 ), pcbIUScale.mmToIU( 0.5 ) ) );
                    push( commit );
                    done( "move a footprint with a keepout area" );
                }

                {
                    BOARD_COMMIT commit( &m_toolManager, true, false );
                    commit.Modify( footprint );
                    footprint->Flip( footprint->GetPosition(), FLIP_DIRECTION::LEFT_RIGHT );
                    push( commit );
                    done( "flip a footprint with a keepout area" );
                }

                deleteForUndo( footprint );
                done( "delete a footprint with a keepout area" );
                undoDelete( footprint );
                done( "undo the delete of a footprint with a keepout area" );

                FOOTPRINT* duplicate = static_cast<FOOTPRINT*>( footprint->Duplicate( IGNORE_PARENT_GROUP ) );
                duplicate->Move( VECTOR2I( pcbIUScale.mmToIU( 3 ), pcbIUScale.mmToIU( 3 ) ) );

                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Add( duplicate );
                push( commit );
                done( "add a copy of a footprint with a keepout area" );
            }

            {
                FOOTPRINT* under = pickFootprintWithNets();
                BOX2I      area = under->GetBoundingBox();
                ZONE*      keepout = new ZONE( m_board.get() );

                keepout->SetIsRuleArea( true );
                keepout->SetZoneName( wxString::Format( wxS( "K4 keepout %d" ), round ) );
                keepout->SetLayer( under->GetLayer() );
                keepout->SetDoNotAllowTracks( true );
                keepout->SetDoNotAllowVias( true );
                keepout->SetDoNotAllowZoneFills( true );
                keepout->SetDoNotAllowPads( false );
                keepout->SetDoNotAllowFootprints( false );
                keepout->AppendCorner( area.GetOrigin(), -1 );
                keepout->AppendCorner( VECTOR2I( area.GetRight(), area.GetTop() ), -1 );
                keepout->AppendCorner( area.GetEnd(), -1 );
                keepout->AppendCorner( VECTOR2I( area.GetLeft(), area.GetBottom() ), -1 );

                {
                    BOARD_COMMIT commit( &m_toolManager, true, false );
                    commit.Add( keepout );
                    push( commit );
                    done( "add a keepout area" );
                }

                {
                    BOARD_COMMIT commit( &m_toolManager, true, false );
                    commit.Modify( keepout );
                    keepout->Move( VECTOR2I( pcbIUScale.mmToIU( 1 ), 0 ) );
                    push( commit );
                    done( "move a keepout area" );
                }

                deleteForUndo( keepout );
                done( "delete a keepout area" );
            }

            // Change the rules: the default net class's clearance, then a custom rule, then the clearance put back, as
            // the rules editor and board setup do, each a settings set for the check board.  Putting it back keeps the
            // next round's checks at the board's own count of violations: the wider clearance multiplies them, and the
            // time of every check after it, several times over.
            if( aChangeRules )
            {
                BOARD_DESIGN_SETTINGS&    settings = m_board->GetDesignSettings();
                std::shared_ptr<NETCLASS> defaultClass = settings.m_NetSettings->GetDefaultNetclass();
                const int                 clearance = defaultClass->GetClearance();

                defaultClass->SetClearance( clearance + pcbIUScale.mmToIU( 0.02 ) );
                settings.m_NetSettings->ClearAllCaches();
                m_board->SynchronizeNetsAndNetClasses( false );
                engine().InitEngine( m_rulesPath );

                m_check->Apply( DRC_CHECK_BOARD_SETTINGS::Capture( *m_board, m_rulesPath ) );
                compare( aName + " edit " + std::to_string( edit++ ) + ": a net class clearance rule changed" );

                m_rulesPath = writeRules( wxString::Format( wxS( "(rule \"k4 rule %d\"\n"
                                                                 "   (constraint clearance (min %.3fmm))\n"
                                                                 "   (condition \"A.Type == 'Via'\"))" ),
                                                            round, 0.25 + 0.05 * round ) );
                engine().InitEngine( m_rulesPath );

                m_check->Apply( DRC_CHECK_BOARD_SETTINGS::Capture( *m_board, m_rulesPath ) );
                compare( aName + " edit " + std::to_string( edit++ ) + ": a custom rule added" );

                defaultClass->SetClearance( clearance );
                settings.m_NetSettings->ClearAllCaches();
                m_board->SynchronizeNetsAndNetClasses( false );
                engine().InitEngine( m_rulesPath );

                m_check->Apply( DRC_CHECK_BOARD_SETTINGS::Capture( *m_board, m_rulesPath ) );
                compare( aName + " edit " + std::to_string( edit++ ) + ": a net class clearance rule put back" );
            }
        }
    }
};

} // namespace


BOOST_AUTO_TEST_SUITE( DRCCheckBoard )


// A copy of a board, built and then kept up to date through a varied sequence of edits, must equal the board in
// every comparison, on three boards of the kept trees' tests and one with custom rules.  The two smaller boards take
// two rounds, the second after the rules have changed; the third, whose footprints have keepout areas, takes one, for
// its full DRC takes several times as long.
BOOST_FIXTURE_TEST_CASE( CopyEqualsTheBoardThroughEdits, CHECK_BOARD_FIXTURE )
{
    struct BOARD_TO_EDIT
    {
        wxString    m_path;
        std::string m_name;
        int         m_rounds;
    };

    const std::vector<BOARD_TO_EDIT> boards = {
        { "../../../demos/pic_programmer/pic_programmer", "pic_programmer", 2 },
        { "../../../demos/stickhub/StickHub", "StickHub", 2 },
        { "../../../demos/royalblue54L_feather/RoyalBlue54L-Feather", "RoyalBlue54L-Feather", 1 },
    };

    unsigned seed = 344;

    for( const BOARD_TO_EDIT& board : boards )
    {
        load( board.m_path );
        build( board.m_name );
        compare( board.m_name + " as built" );
        runEditSequence( board.m_name, seed++, board.m_rounds, true );
    }

    BOOST_TEST_MESSAGE( m_comparisons << " comparisons, " << m_violationsCompared << " violations compared, "
                                      << m_keptTreesChecked << " kept trees of the copy checked" );
    BOOST_CHECK_GT( m_violationsCompared, 0u );
    BOOST_CHECK_GT( m_keptTreesChecked, 20 );
}


// The largest demo board: 25,000 tracks and vias, ten copper layers, 125 zones and custom rules.  Its copy is timed
// and its memory measured, and it is compared as built and after one round of every kind of edit, each taken by the
// check board on its own.  Comparing a board this size takes seconds, so the comparison after every edit, and the rule
// changes, are the smaller boards' (CopyEqualsTheBoardThroughEdits).  A copy that an edit here put wrong stays wrong
// unless a later edit replaces the same item, and the comparison at the end finds it.
BOOST_FIXTURE_TEST_CASE( CopyOfTheLargestDemoEqualsTheBoard, CHECK_BOARD_FIXTURE )
{
    load( "../../../demos/jetson-agx-thor-baseboard/jetson-agx-thor-baseboard" );

    BOOST_REQUIRE( m_rulesPath.FileExists() );

    build( "jetson-agx-thor-baseboard" );
    compare( "jetson-agx-thor-baseboard as built" );
    runEditSequence( "jetson-agx-thor-baseboard", 340, 1, false, false );
    compare( "jetson-agx-thor-baseboard after the edits" );

    BOOST_TEST_MESSAGE( m_comparisons << " comparisons, " << m_violationsCompared << " violations compared, "
                                      << m_keptTreesChecked << " kept trees of the copy checked" );
}


// The component classes, static and dynamic, are definitions the items alone do not carry: a copy made from items
// alone asserted and lost them.  Rules that select by class must find the same items on the copy.
BOOST_FIXTURE_TEST_CASE( ComponentClassesAreCopied, CHECK_BOARD_FIXTURE )
{
    load( "component_classes_drc" );

    int withClass = 0;

    for( FOOTPRINT* footprint : m_board->Footprints() )
        withClass += !footprint->GetComponentClass()->IsEmpty();

    BOOST_REQUIRE_GT( withClass, 0 );

    build( "component_classes_drc" );
    compare( "component classes as built" );
    runEditSequence( "component_classes_drc", 7, 1, true );
}


// Copper text that names a project variable and a board variable shapes copper, so the copy must resolve both as the
// board does, and follow a change of the project's variable.
BOOST_FIXTURE_TEST_CASE( TextVariablesAreCopied, CHECK_BOARD_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer" );

    BOOST_REQUIRE( m_board->GetProject() );

    m_board->GetProject()->GetTextVars()[wxS( "K4_PROJECT_VARIABLE" )] = wxS( "WIDE PROJECT TEXT" );

    std::map<wxString, wxString> properties = m_board->GetProperties();
    properties[wxS( "K4_BOARD_VARIABLE" )] = wxS( "BOARD" );
    m_board->SetProperties( properties );

    PCB_TRACK* nearTrack = m_board->Tracks().front();

    for( const wxString& content : { wxS( "${K4_PROJECT_VARIABLE}" ), wxS( "${K4_BOARD_VARIABLE} ${PROJECTNAME}" ) } )
    {
        PCB_TEXT* text = new PCB_TEXT( m_board.get() );
        text->SetLayer( nearTrack->GetLayer() );
        text->SetText( content );
        text->SetTextSize( VECTOR2I( pcbIUScale.mmToIU( 1.5 ), pcbIUScale.mmToIU( 1.5 ) ) );
        text->SetPosition( nearTrack->GetStart() );

        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Add( text );
        push( commit );
        m_recorder.Clear();
    }

    build( "text variables" );
    compare( "text variables as built" );

    m_board->GetProject()->GetTextVars()[wxS( "K4_PROJECT_VARIABLE" )] = wxS( "X" );
    m_check->Apply( DRC_CHECK_BOARD_SETTINGS::Capture( *m_board, m_rulesPath ) );
    compare( "a project variable changed" );

    // The copy's project is its own: the board's variable changing does not reach the copy until a settings set does
    m_board->GetProject()->GetTextVars()[wxS( "K4_PROJECT_VARIABLE" )] = wxS( "CHANGED AGAIN" );
    BOOST_CHECK( m_check->GetBoard()->GetProject()->GetTextVars()[wxS( "K4_PROJECT_VARIABLE" )] == wxS( "X" ) );
}


// Removing items and nets, and taking a pad from a footprint, as a commit hears them; and a change set holds no
// pointer into the board, so the board's items can be freed before the copy applies it.
BOOST_FIXTURE_TEST_CASE( ChangeSetsOutliveTheBoardItems, CHECK_BOARD_FIXTURE )
{
    load( "../../../demos/stickhub/StickHub" );
    build( "StickHub" );

    FOOTPRINT* footprint = m_board->Footprints().front();
    PAD*       pad = footprint->Pads().back();

    {
        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Remove( pad );
        push( commit );
    }

    PCB_TRACK* track = m_board->Tracks().back();

    {
        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Remove( track );
        push( commit );
    }

    auto changes = DRC_CHECK_BOARD_CHANGES::Capture( *m_board, m_recorder.m_added, m_recorder.m_removed,
                                                     m_recorder.m_changed );
    m_recorder.Clear();

    BOOST_CHECK_EQUAL( changes->ItemCount(), 1u );    // the footprint, without its pad
    BOOST_CHECK_EQUAL( changes->RemovedCount(), 1u ); // the track

    // Free what the commits removed before the copy takes the change, as an undo list that is full does
    delete pad;
    delete track;

    m_check->Apply( std::move( changes ) );
    compare( "a pad and a track removed" );
}


BOOST_AUTO_TEST_SUITE_END()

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
#include <boost/test/unit_test.hpp>
#include <boost/test/unit_test.hpp>

#include <eda_base_frame.h>
#include <frame_type.h>
#include <hotkeys_basic.h>
#include <hotkey_defaults.h>
#include <kiid.h>
#include <selection_memory.h>
#include <tool/action_manager.h>
#include <tool/actions.h>
#include <tool/tool_event.h>

namespace
{
const SELECTION_MEMORY::ITEM_EXISTS everythingExists = []( const KIID& )
{
    return true;
};

std::vector<KIID> makeIds( int aCount )
{
    std::vector<KIID> ids;

    for( int i = 0; i < aCount; ++i )
        ids.emplace_back();

    return ids;
}

int altiumKey( const TOOL_ACTION& aAction )
{
    return ACTION_MANAGER::ResolveHotKey( aAction, std::map<std::string, int>(), BuildDefaultHotKeyLayer(),
                                          HOTKEY_BINDING_MAP() )
            .first;
}
} // namespace


BOOST_AUTO_TEST_SUITE( SelectionMemory )

BOOST_AUTO_TEST_CASE( StoreThenRecallGivesTheItemsInTheOrderTheyWereStored )
{
    SELECTION_MEMORY  memory;
    std::vector<KIID> ids = makeIds( 4 );

    BOOST_CHECK( memory.Store( 1, ids ) );
    BOOST_CHECK( memory.Recall( 1, everythingExists ) == ids );
    BOOST_CHECK( memory.Recall( 0, everythingExists ).empty() );
    BOOST_CHECK_EQUAL( memory.Count( 1 ), 4 );
}


BOOST_AUTO_TEST_CASE( StoreReplacesAndAddKeepsAndDoesNotRepeat )
{
    SELECTION_MEMORY  memory;
    std::vector<KIID> ids = makeIds( 3 );

    memory.Store( 0, { ids[0], ids[1] } );
    memory.Store( 0, { ids[2] } );
    BOOST_CHECK( memory.Items( 0 ) == std::vector<KIID>( { ids[2] } ) );

    memory.Add( 0, { ids[0], ids[2] } );
    BOOST_CHECK( memory.Items( 0 ) == std::vector<KIID>( { ids[2], ids[0] } ) );
}


BOOST_AUTO_TEST_CASE( ItemsThatNoLongerExistAreDroppedFromTheMemory )
{
    SELECTION_MEMORY  memory;
    std::vector<KIID> ids = makeIds( 3 );

    memory.Store( 2, ids );

    const KIID deleted = ids[1];
    auto       exists = [&]( const KIID& aId )
    {
        return aId != deleted;
    };

    BOOST_CHECK( memory.Recall( 2, exists ) == std::vector<KIID>( { ids[0], ids[2] } ) );

    // The drop is for good: an item that comes back by chance, such as an undone deletion, is not recalled
    BOOST_CHECK_EQUAL( memory.Count( 2 ), 2 );
    BOOST_CHECK( memory.Recall( 2, everythingExists ) == std::vector<KIID>( { ids[0], ids[2] } ) );
}


BOOST_AUTO_TEST_CASE( AMemorySurvivesAnEditThatKeepsItsItems )
{
    SELECTION_MEMORY  memory;
    std::vector<KIID> ids = makeIds( 2 );

    memory.Store( 4, ids );

    // Editing never changes an identifier, so the memory is whole afterwards
    BOOST_CHECK( memory.Recall( 4, everythingExists ) == ids );
    BOOST_CHECK( memory.Recall( 4, everythingExists ) == ids );
}


BOOST_AUTO_TEST_CASE( ALockedMemoryRefusesStoreAddAndClear )
{
    SELECTION_MEMORY  memory;
    std::vector<KIID> ids = makeIds( 2 );

    memory.Store( 3, { ids[0] } );
    memory.SetLocked( 3, true );

    BOOST_CHECK( !memory.Store( 3, { ids[1] } ) );
    BOOST_CHECK( !memory.Add( 3, { ids[1] } ) );
    BOOST_CHECK( !memory.Clear( 3 ) );
    memory.ClearAll();
    BOOST_CHECK( memory.Items( 3 ) == std::vector<KIID>( { ids[0] } ) );

    memory.SetLocked( 3, false );
    BOOST_CHECK( memory.Clear( 3 ) );
    BOOST_CHECK( memory.IsEmpty( 3 ) );
}


BOOST_AUTO_TEST_CASE( ClearAllEmptiesEveryUnlockedMemory )
{
    SELECTION_MEMORY memory;

    for( int slot = 0; slot < SELECTION_MEMORY::SLOT_COUNT; ++slot )
        memory.Store( slot, makeIds( 1 ) );

    memory.ClearAll();

    for( int slot = 0; slot < SELECTION_MEMORY::SLOT_COUNT; ++slot )
        BOOST_CHECK( memory.IsEmpty( slot ) );
}


BOOST_AUTO_TEST_CASE( ASlotOutsideTheEightIsRefused )
{
    SELECTION_MEMORY memory;

    BOOST_CHECK( !memory.Store( -1, makeIds( 1 ) ) );
    BOOST_CHECK( !memory.Store( SELECTION_MEMORY::SLOT_COUNT, makeIds( 1 ) ) );
    BOOST_CHECK( memory.Recall( 9, everythingExists ).empty() );
}


BOOST_AUTO_TEST_CASE( MemoriesBelongToTheirDocumentAndAreClearedWhenItIsClosed )
{
    SELECTION_MEMORY memory;
    int              firstDocument = 0;
    int              secondDocument = 0;

    BOOST_CHECK( !memory.BindDocument( &firstDocument ) );
    memory.Store( 0, makeIds( 2 ) );
    memory.SetLocked( 0, true );

    // The same document again changes nothing
    BOOST_CHECK( !memory.BindDocument( &firstDocument ) );
    BOOST_CHECK_EQUAL( memory.Count( 0 ), 2 );

    // Another document: the first one was closed, its memories and locks go with it
    BOOST_CHECK( memory.BindDocument( &secondDocument ) );
    BOOST_CHECK( memory.IsEmpty( 0 ) );
    BOOST_CHECK( !memory.IsLocked( 0 ) );
}


BOOST_AUTO_TEST_CASE( TheStatusTextIsTheOneTheAltiumPanelShows )
{
    SELECTION_MEMORY memory;

    BOOST_CHECK_EQUAL( memory.StatusText( 1 ), wxString( "Memory 2 is empty" ) );

    memory.Store( 1, makeIds( 1 ) );
    BOOST_CHECK_EQUAL( memory.StatusText( 1 ), wxString( "1 Object" ) );

    memory.Store( 1, makeIds( 4 ) );
    BOOST_CHECK_EQUAL( memory.StatusText( 1 ), wxString( "4 Objects" ) );
}


BOOST_AUTO_TEST_CASE( TheGenerationChangesWithEveryChange )
{
    SELECTION_MEMORY memory;
    unsigned         generation = memory.Generation();

    memory.Store( 0, makeIds( 1 ) );
    BOOST_CHECK( memory.Generation() != generation );
    generation = memory.Generation();

    memory.SetLocked( 0, true );
    BOOST_CHECK( memory.Generation() != generation );
    generation = memory.Generation();

    // Reading changes nothing
    memory.Recall( 0, everythingExists );
    memory.Count( 0 );
    BOOST_CHECK( memory.Generation() == generation );
}


BOOST_AUTO_TEST_CASE( TheAltiumProfileBindsTheKeysOfTheEightMemories )
{
    for( int slot = 0; slot < SELECTION_MEMORY::SLOT_COUNT; ++slot )
    {
        const int digit = '1' + slot;

        BOOST_CHECK_EQUAL( altiumKey( ACTIONS::selectionMemoryStore[slot] ), MD_CTRL + digit );
        BOOST_CHECK_EQUAL( altiumKey( ACTIONS::selectionMemoryRecall[slot] ), MD_ALT + digit );
        BOOST_CHECK_EQUAL( altiumKey( ACTIONS::selectionMemoryApply[slot] ), MD_CTRL + MD_SHIFT + digit );
        BOOST_CHECK_EQUAL( altiumKey( ACTIONS::selectionMemoryAddToSelection[slot] ), MD_ALT + MD_SHIFT + digit );
    }

    BOOST_CHECK_EQUAL( altiumKey( ACTIONS::selectionMemoryPanel ), MD_CTRL + 'Q' );
}


BOOST_AUTO_TEST_CASE( CtrlQShowsThePanelInEveryEditorIncludingTheLibraryEditors )
{
    // The footprint editor keys are the PCB editor's scope and the symbol editor's the schematic editor's
    for( const std::string& scope : { std::string( "pcbnew." ), std::string( "eeschema." ) } )
    {
        const int key = ACTION_MANAGER::ResolveHotKey( ACTIONS::selectionMemoryPanel, std::map<std::string, int>(),
                                                       BuildDefaultHotKeyLayer(), HOTKEY_BINDING_MAP(), scope )
                                .first;

        BOOST_CHECK_EQUAL( key, MD_CTRL + 'Q' );
    }

    // Quitting is Ctrl+Shift+Q in every editor, so Ctrl+Q is free for the panel; only the project manager quits on it
    for( FRAME_T frame : { FRAME_PCB_EDITOR, FRAME_FOOTPRINT_EDITOR, FRAME_FOOTPRINT_VIEWER, FRAME_SCH,
                           FRAME_SCH_SYMBOL_EDITOR, FRAME_SCH_VIEWER, FRAME_GERBER, FRAME_PL_EDITOR } )
    {
        BOOST_CHECK_EQUAL( EDA_BASE_FRAME::QuitAcceleratorFlags( frame ), wxACCEL_CTRL | wxACCEL_SHIFT );
    }

    BOOST_CHECK_EQUAL( EDA_BASE_FRAME::QuitAcceleratorFlags( KICAD_MAIN_FRAME_T ), wxACCEL_CTRL );
}

BOOST_AUTO_TEST_SUITE_END()

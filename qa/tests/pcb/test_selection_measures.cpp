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
 * The message panel's length and area of a selection count each item once, however deeply it is grouped (#1221).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <board.h>
#include <pcb_group.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <tools/pcb_control.h>
#include <tools/pcb_selection.h>
#include <units_provider.h>
#include <widgets/msgpanel.h>

namespace
{

PCB_TRACK* addTrack( BOARD& aBoard, PCB_GROUP* aGroup, int aRow )
{
    PCB_TRACK* track = new PCB_TRACK( &aBoard );
    track->SetStart( { 0, pcbIUScale.mmToIU( aRow ) } );
    track->SetEnd( { pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( aRow ) } );
    track->SetWidth( pcbIUScale.mmToIU( 1 ) );
    track->SetLayer( F_Cu );
    aBoard.Add( track );

    if( aGroup )
        aGroup->AddItem( track );

    return track;
}

PCB_SHAPE* addSilkLine( BOARD& aBoard, PCB_GROUP* aGroup, int aRow )
{
    PCB_SHAPE* line = new PCB_SHAPE( &aBoard, SHAPE_T::SEGMENT );
    line->SetStart( { 0, pcbIUScale.mmToIU( aRow ) } );
    line->SetEnd( { pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( aRow ) } );
    line->SetWidth( pcbIUScale.mmToIU( 1 ) );
    line->SetLayer( F_SilkS );
    aBoard.Add( line );

    if( aGroup )
        aGroup->AddItem( line );

    return line;
}

PCB_GROUP* addGroup( BOARD& aBoard, PCB_GROUP* aParent )
{
    PCB_GROUP* group = new PCB_GROUP( &aBoard );
    aBoard.Add( group );

    if( aParent )
        aParent->AddItem( group );

    return group;
}

wxString shown( const BOARD& aBoard, const PCB_SELECTION& aSelection, const wxString& aLabel )
{
    UNITS_PROVIDER              units( pcbIUScale, EDA_UNITS::MM );
    std::vector<MSG_PANEL_ITEM> items;

    PCB_CONTROL::AppendSelectionMeasures( aSelection, aBoard, units, items );

    for( const MSG_PANEL_ITEM& item : items )
    {
        if( item.GetUpperText() == aLabel )
            return item.GetLowerText();
    }

    return wxEmptyString;
}

} // namespace

BOOST_AUTO_TEST_SUITE( SelectionMeasures )

BOOST_AUTO_TEST_CASE( ItemsInNestedGroupsCountOnce )
{
    // The same four lines, 10 mm long and 1 mm wide, loose, in one group, and three groups deep
    for( int depth : { 0, 1, 3 } )
    {
        BOOST_TEST_CONTEXT( "depth " << depth )
        {
            BOARD      board;
            PCB_GROUP* outer = nullptr;
            PCB_GROUP* inner = nullptr;

            for( int level = 0; level < depth; ++level )
            {
                inner = addGroup( board, inner );

                if( !outer )
                    outer = inner;
            }

            PCB_SELECTION tracks;
            PCB_TRACK*    firstTrack = addTrack( board, inner, 0 );
            PCB_TRACK*    looseTrack = addTrack( board, nullptr, 5 );
            PCB_SHAPE*    firstLine = addSilkLine( board, inner, 10 );
            PCB_SHAPE*    looseLine = addSilkLine( board, nullptr, 15 );

            tracks.Add( outer ? static_cast<EDA_ITEM*>( outer ) : firstTrack );

            if( !outer )
                tracks.Add( firstLine );

            tracks.Add( looseTrack );
            tracks.Add( looseLine );

            BOOST_CHECK_EQUAL( shown( board, tracks, wxS( "Selected 2D Length" ) ), wxS( "40.0000 mm" ) );

            // Four times 10 mm by 1 mm with round ends, as the polygons which measure them
            BOOST_CHECK_EQUAL( shown( board, tracks, wxS( "Selected 2D Total Area" ) ), wxS( "43.069 mm²" ) );
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

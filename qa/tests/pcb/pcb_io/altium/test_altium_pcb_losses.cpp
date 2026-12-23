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

#include <pcb/pcb_io/altium/altium_pcb_losses.h>

#include <set>

#include <wx/string.h>

// What the PCB Altium writers cannot write is counted under a kind, whose sentence the user reads in the export report
// (#820). Each kind has a sentence of its own, and a few are written out here as the user reads them, so a change to
// one shows in review.

BOOST_AUTO_TEST_SUITE( AltiumPcbLosses )


BOOST_AUTO_TEST_CASE( EveryKindHasASentenceOfItsOwn )
{
    std::set<wxString> sentences;
    const int          count = static_cast<int>( ALTIUM_PCB_LOSS::COUNT );

    for( int ii = 0; ii < count; ++ii )
    {
        wxString sentence = AltiumPcbLossText( static_cast<ALTIUM_PCB_LOSS>( ii ) );

        BOOST_TEST_CONTEXT( "kind " << ii )
        {
            BOOST_CHECK( !sentence.IsEmpty() );
            BOOST_CHECK( sentences.insert( sentence ).second );
        }
    }

    BOOST_CHECK_EQUAL( sentences.size(), 49u );
    BOOST_CHECK( AltiumPcbLossText( ALTIUM_PCB_LOSS::COUNT ).IsEmpty() );
}


BOOST_AUTO_TEST_CASE( TheReportReadsAsBefore )
{
    BOOST_CHECK_EQUAL( AltiumPcbLossText( ALTIUM_PCB_LOSS::HIDDEN_TEXT ), wxS( "hidden text" ) );
    BOOST_CHECK_EQUAL( AltiumPcbLossText( ALTIUM_PCB_LOSS::ZONE_PRIORITIES ),
                       wxS( "zone priorities (the lowest comes back as 0, the order kept)" ) );
    BOOST_CHECK_EQUAL( AltiumPcbLossText( ALTIUM_PCB_LOSS::ORTHOGONAL_OR_LEADER_DIMENSION ),
                       wxS( "orthogonal or leader dimension (the reader has no counterpart for either)" ) );
    BOOST_CHECK_EQUAL( AltiumPcbLossText( ALTIUM_PCB_LOSS::NET_BEYOND_FILE_LIMIT ),
                       wxS( "net beyond the 65534 a file holds" ) );
}


BOOST_AUTO_TEST_SUITE_END()

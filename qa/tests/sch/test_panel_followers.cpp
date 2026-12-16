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
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <symbol_editor/panel_followers.h>


BOOST_AUTO_TEST_SUITE( PanelFollowers )


BOOST_AUTO_TEST_CASE( EachOwnerRunsOnceAndAddingAgainReplaces )
{
    PANEL_FOLLOWERS  followers;
    std::vector<int> ran;
    int              first = 0, second = 0;

    BOOST_CHECK( followers.IsEmpty() );
    followers.Add( &first,
                   [&]()
                   {
                       ran.push_back( 1 );
                   } );
    followers.Add( &second,
                   [&]()
                   {
                       ran.push_back( 2 );
                   } );
    followers.Add( &first,
                   [&]()
                   {
                       ran.push_back( 3 );
                   } );
    followers.RunAll();

    std::vector<int> expected = { 2, 3 };
    BOOST_CHECK_EQUAL_COLLECTIONS( ran.begin(), ran.end(), expected.begin(), expected.end() );

    followers.Remove( &first );
    followers.Remove( &second );
    BOOST_CHECK( followers.IsEmpty() );
}


BOOST_AUTO_TEST_CASE( AFollowerRemovedDuringAFollowIsNotRun )
{
    PANEL_FOLLOWERS  followers;
    std::vector<int> ran;
    int              closing = 0, closed = 0, last = 0;

    // The first follow closes its own window and another, as a dialog closed from inside a follow would
    followers.Add( &closing,
                   [&]()
                   {
                       ran.push_back( 1 );
                       followers.Remove( &closing );
                       followers.Remove( &closed );
                   } );
    followers.Add( &closed,
                   [&]()
                   {
                       ran.push_back( 2 );
                   } );
    followers.Add( &last,
                   [&]()
                   {
                       ran.push_back( 3 );
                   } );
    followers.RunAll();

    std::vector<int> expected = { 1, 3 };
    BOOST_CHECK_EQUAL_COLLECTIONS( ran.begin(), ran.end(), expected.begin(), expected.end() );

    ran.clear();
    followers.RunAll();
    expected = { 3 };
    BOOST_CHECK_EQUAL_COLLECTIONS( ran.begin(), ran.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_SUITE_END()

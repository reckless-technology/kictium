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
 * @file
 * R7, stage 1 (#516): Ctrl+W in a route shows or hides the clearance outline of the route in hand for the session,
 * whatever the display option says; items being dragged keep to the option.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <optional>

#include <pcbnew_settings.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>

BOOST_AUTO_TEST_SUITE( RouteClearanceKey )


BOOST_AUTO_TEST_CASE( TheOptionDecidesUntilTheKeyIsPressed )
{
    const struct
    {
        int  option;
        bool track;
        bool via;
        bool edited;
    } cases[] = { {
                          DO_NOT_SHOW_CLEARANCE,
                          false,
                          false,
                          false,
                  },
                  { SHOW_WHILE_ROUTING, true, false, false },
                  { SHOW_WITH_VIA_WHILE_ROUTING, true, true, false },
                  { SHOW_WITH_VIA_WHILE_ROUTING_OR_DRAGGING, true, true, true },
                  { SHOW_WITH_VIA_ALWAYS, true, true, true } };

    for( const auto& entry : cases )
    {
        BOOST_TEST_INFO( "option " << entry.option );
        BOOST_CHECK_EQUAL( ShowsClearance( entry.option, std::nullopt, true, false, false ), entry.track );
        BOOST_CHECK_EQUAL( ShowsClearance( entry.option, std::nullopt, false, true, false ), entry.via );
        BOOST_CHECK_EQUAL( ShowsClearance( entry.option, std::nullopt, true, false, true ), entry.edited );
        BOOST_CHECK( !ShowsClearance( entry.option, std::nullopt, false, false, false ) );
    }
}


BOOST_AUTO_TEST_CASE( TheKeysChoiceDecidesForTheRouteInHandOnly )
{
    for( int option = DO_NOT_SHOW_CLEARANCE; option <= SHOW_WITH_VIA_ALWAYS; option++ )
    {
        for( bool choice : { false, true } )
        {
            BOOST_TEST_INFO( "option " << option << ", choice " << choice );

            // The route's tracks and vias follow the choice
            BOOST_CHECK_EQUAL( ShowsClearance( option, choice, true, false, false ), choice );
            BOOST_CHECK_EQUAL( ShowsClearance( option, choice, false, true, false ), choice );

            // A drag keeps to the option, and nothing else has an outline
            BOOST_CHECK_EQUAL( ShowsClearance( option, choice, true, false, true ),
                               ShowsClearance( option, std::nullopt, true, false, true ) );
            BOOST_CHECK( !ShowsClearance( option, choice, false, false, false ) );
        }
    }
}


BOOST_AUTO_TEST_CASE( APressFlipsTheRouteAndTwoPressesGiveTheOptionBack )
{
    for( int option = DO_NOT_SHOW_CLEARANCE; option <= SHOW_WITH_VIA_ALWAYS; option++ )
    {
        BOOST_TEST_INFO( "option " << option );

        const std::optional<bool> once = NextRouteClearanceChoice( option, std::nullopt );
        const std::optional<bool> twice = NextRouteClearanceChoice( option, once );

        // One press: the route's track the other way from the option
        BOOST_CHECK_EQUAL( ShowsClearance( option, once, true, false, false ),
                           !ShowsClearance( option, std::nullopt, true, false, false ) );

        // Two: the option decides again, for a track and for a via, routed or dragged
        BOOST_CHECK( !twice );

        for( bool isVia : { false, true } )
        {
            for( bool isEdit : { false, true } )
            {
                BOOST_CHECK_EQUAL( ShowsClearance( option, twice, !isVia, isVia, isEdit ),
                                   ShowsClearance( option, std::nullopt, !isVia, isVia, isEdit ) );
            }
        }
    }
}


/// The choice is kept with the routing settings, which the router tool's Reset loads into the router it makes anew
BOOST_AUTO_TEST_CASE( TheChoiceOutlivesTheRouterMadeAnew )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );

    {
        PNS::ROUTER first;
        first.LoadSettings( &settings );
        first.Settings().SetRouteClearanceChoice(
                NextRouteClearanceChoice( SHOW_WHILE_ROUTING, first.Settings().RouteClearanceChoice() ) );
    }

    PNS::ROUTER second;
    second.LoadSettings( &settings );

    BOOST_CHECK( second.Settings().RouteClearanceChoice() == std::optional<bool>( false ) );
    BOOST_CHECK( !ShowsClearance( SHOW_WHILE_ROUTING, second.Settings().RouteClearanceChoice(), true, false, false ) );
}


BOOST_AUTO_TEST_SUITE_END()

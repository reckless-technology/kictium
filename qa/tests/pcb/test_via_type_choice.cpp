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
 * R10 (#528): the via types `6` steps through and `8` lists for a layer change, by the stackup.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board_stackup_manager/board_stackup.h>
#include <board_stackup_manager/stackup_predefined_prms.h>
#include <router/via_type_choice.h>

#include <utility>
#include <variant>
#include <vector>


namespace
{

/// A layer of a stackup, top down: a copper layer by its id, or a dielectric by its type name
using STACKUP_LAYER = std::variant<PCB_LAYER_ID, wxString>;


/// A stackup of @a aLayers, top down
void build( BOARD_STACKUP& aStackup, const std::vector<STACKUP_LAYER>& aLayers )
{
    for( const STACKUP_LAYER& layer : aLayers )
    {
        if( const PCB_LAYER_ID* copper = std::get_if<PCB_LAYER_ID>( &layer ) )
        {
            BOARD_STACKUP_ITEM* item = new BOARD_STACKUP_ITEM( BS_ITEM_TYPE_COPPER );
            item->SetBrdLayerId( *copper );
            item->SetTypeName( KEY_COPPER );
            aStackup.Add( item );
        }
        else
        {
            BOARD_STACKUP_ITEM* item = new BOARD_STACKUP_ITEM( BS_ITEM_TYPE_DIELECTRIC );
            item->SetTypeName( std::get<wxString>( layer ) );
            aStackup.Add( item );
        }
    }
}


using TYPES = std::vector<VIATYPE>;


/// A 1+2+1 build: a prepreg hop onto each side of a core
struct ONE_TWO_ONE
{
    ONE_TWO_ONE() { build( m_stackup, { F_Cu, KEY_PREPREG, In1_Cu, KEY_CORE, In2_Cu, KEY_PREPREG, B_Cu } ); }

    BOARD_STACKUP m_stackup;
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( ViaTypeChoice, ONE_TWO_ONE )


// Between the outside layers only a through via goes
BOOST_AUTO_TEST_CASE( OutsideToOutsideIsThroughOnly )
{
    BOOST_CHECK( PossibleViaTypes( m_stackup, F_Cu, B_Cu ) == TYPES( { VIATYPE::THROUGH } ) );
    BOOST_CHECK( PossibleViaTypes( m_stackup, B_Cu, F_Cu ) == TYPES( { VIATYPE::THROUGH } ) );
}


// One prepreg between an outside layer and its neighbor: through, blind and micro, in the order 6 steps
BOOST_AUTO_TEST_CASE( AHopOntoTheCoreOffersAMicroVia )
{
    const TYPES expected = { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::MICROVIA };

    BOOST_CHECK( PossibleViaTypes( m_stackup, F_Cu, In1_Cu ) == expected );
    BOOST_CHECK( PossibleViaTypes( m_stackup, In2_Cu, B_Cu ) == expected );
    BOOST_CHECK( PossibleViaTypes( m_stackup, B_Cu, In2_Cu ) == expected );
}


// Two dielectrics, or the core, are no micro via's: blind from outside, buried between inside layers
BOOST_AUTO_TEST_CASE( ThroughTheCoreThereIsNoMicroVia )
{
    BOOST_CHECK( PossibleViaTypes( m_stackup, F_Cu, In2_Cu ) == TYPES( { VIATYPE::THROUGH, VIATYPE::BLIND } ) );
    BOOST_CHECK( PossibleViaTypes( m_stackup, In1_Cu, In2_Cu ) == TYPES( { VIATYPE::THROUGH, VIATYPE::BURIED } ) );
}


// A via that stays on its layer has no span to choose
BOOST_AUTO_TEST_CASE( OneLayerIsThroughOnly )
{
    BOOST_CHECK( PossibleViaTypes( m_stackup, In1_Cu, In1_Cu ) == TYPES( { VIATYPE::THROUGH } ) );
}


// A 2+2+2 build stacks micro vias: a prepreg hop between two inside layers offers a buried via and a micro via
BOOST_AUTO_TEST_CASE( AnInsideHopOffersBuriedAndMicro )
{
    BOARD_STACKUP stackup;
    build( stackup, { F_Cu, KEY_PREPREG, In1_Cu, KEY_PREPREG, In2_Cu, KEY_CORE, In3_Cu, KEY_PREPREG, In4_Cu,
                      KEY_PREPREG, B_Cu } );

    BOOST_CHECK( PossibleViaTypes( stackup, In1_Cu, In2_Cu )
                 == TYPES( { VIATYPE::THROUGH, VIATYPE::BURIED, VIATYPE::MICROVIA } ) );
    BOOST_CHECK( PossibleViaTypes( stackup, F_Cu, In2_Cu ) == TYPES( { VIATYPE::THROUGH, VIATYPE::BLIND } ) );
}


// 6 steps through the possible types and round; from a type that is not possible it starts again at through
BOOST_AUTO_TEST_CASE( SixStepsRound )
{
    const TYPES types = { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::MICROVIA };

    BOOST_CHECK( NextViaType( types, VIATYPE::THROUGH ) == VIATYPE::BLIND );
    BOOST_CHECK( NextViaType( types, VIATYPE::BLIND ) == VIATYPE::MICROVIA );
    BOOST_CHECK( NextViaType( types, VIATYPE::MICROVIA ) == VIATYPE::THROUGH );
    BOOST_CHECK( NextViaType( types, VIATYPE::BURIED ) == VIATYPE::THROUGH );
    BOOST_CHECK( NextViaType( TYPES( { VIATYPE::THROUGH } ), VIATYPE::THROUGH ) == VIATYPE::THROUGH );
}

BOOST_AUTO_TEST_SUITE_END()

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

#include <base_units.h>
#include <board.h>
#include <board_design_settings.h>
#include <board_stackup_manager/board_stackup.h>
#include <board_stackup_manager/stackup_predefined_prms.h>
#include <drc/drc_engine.h>
#include <router/via_type_choice.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <memory>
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

// The router's layer pair stands in when it has no other end to aim for, and the pair may not include the route's own
// layer: a blind or micro via between the pair's layers would not reach the route, so only a through via is offered
BOOST_AUTO_TEST_CASE( APairAwayFromTheRouteOffersThroughOnly )
{
    BOOST_CHECK( ViaTypeChoices( m_stackup, { In2_Cu, F_Cu, In1_Cu }, false ) == TYPES( { VIATYPE::THROUGH } ) );
    BOOST_CHECK( ViaTypeChoices( m_stackup, { F_Cu, F_Cu, In1_Cu }, false )
                 == TYPES( { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::MICROVIA } ) );
    BOOST_CHECK( ViaTypeChoices( m_stackup, { In1_Cu, F_Cu, In1_Cu }, false )
                 == TYPES( { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::MICROVIA } ) );
}


// A via that keeps the route on its layer is through only, whatever its layers
BOOST_AUTO_TEST_CASE( StayingOnTheLayerOffersThroughOnly )
{
    BOOST_CHECK( ViaTypeChoices( m_stackup, { F_Cu, F_Cu, In1_Cu }, true ) == TYPES( { VIATYPE::THROUGH } ) );
}

// A layer change while routing names no type: it takes the one chosen with `6` or `8` (#1109)

BOOST_AUTO_TEST_CASE( TheChosenTypeCarriesToEveryLayerChangeThatAllowsIt )
{
    const VIA_LAYER_CHANGE outerToInner{ F_Cu, F_Cu, In1_Cu };

    for( VIATYPE chosen : { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::MICROVIA } )
    {
        BOOST_TEST_INFO( "chosen " << static_cast<int>( chosen ) );
        BOOST_CHECK( ViaTypeForLayerChange( m_stackup, outerToInner, std::nullopt, chosen ) == chosen );
    }
}


BOOST_AUTO_TEST_CASE( WithNoChoiceALayerChangeIsThroughAsBefore )
{
    BOOST_CHECK( ViaTypeForLayerChange( m_stackup, { F_Cu, F_Cu, In1_Cu }, std::nullopt, std::nullopt )
                 == VIATYPE::THROUGH );
}


BOOST_AUTO_TEST_CASE( AChangeThatDoesNotAllowTheTypeGivesThroughAndTheChoiceComesBack )
{
    VIA_TYPE_MEMORY memory;
    BOARD           board;
    memory.Choose( board, VIATYPE::BLIND );

    BOOST_CHECK( ViaTypeForLayerChange( m_stackup, { F_Cu, F_Cu, B_Cu }, std::nullopt, memory.Chosen( board ) )
                 == VIATYPE::THROUGH );
    BOOST_CHECK( ViaTypeForLayerChange( m_stackup, { F_Cu, F_Cu, In1_Cu }, std::nullopt, memory.Chosen( board ) )
                 == VIATYPE::BLIND );

    // A micro via through the core is none either
    BOOST_CHECK( ViaTypeForLayerChange( m_stackup, { F_Cu, F_Cu, In2_Cu }, std::nullopt, VIATYPE::MICROVIA )
                 == VIATYPE::THROUGH );
}


BOOST_AUTO_TEST_CASE( BlindAndBuriedAreOneChoiceNamedByTheLayers )
{
    const VIA_LAYER_CHANGE innerToInner{ In1_Cu, In1_Cu, In2_Cu };
    const VIA_LAYER_CHANGE outerToInner{ F_Cu, F_Cu, In1_Cu };

    BOOST_CHECK( ViaTypeForLayerChange( m_stackup, innerToInner, std::nullopt, VIATYPE::BLIND ) == VIATYPE::BURIED );
    BOOST_CHECK( ViaTypeForLayerChange( m_stackup, outerToInner, std::nullopt, VIATYPE::BURIED ) == VIATYPE::BLIND );
}


BOOST_AUTO_TEST_CASE( ACommandThatNamesATypeKeepsItAndLeavesTheChoiceAlone )
{
    VIA_TYPE_MEMORY memory;
    BOARD           board;
    memory.Choose( board, VIATYPE::BLIND );

    for( VIATYPE named : { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::BURIED, VIATYPE::MICROVIA } )
    {
        BOOST_TEST_INFO( "named " << static_cast<int>( named ) );
        BOOST_CHECK( ViaTypeForLayerChange( m_stackup, { F_Cu, F_Cu, In1_Cu }, named, memory.Chosen( board ) )
                     == named );
    }

    BOOST_CHECK( memory.Chosen( board ) == VIATYPE::BLIND );
}


BOOST_AUTO_TEST_CASE( AChoiceLastsAsLongAsItsBoardAndAnotherStartsWithoutOne )
{
    VIA_TYPE_MEMORY memory;
    BOARD           board;
    BOARD           other;

    BOOST_CHECK( !memory.Chosen( board ) );

    memory.Choose( board, VIATYPE::MICROVIA );
    BOOST_CHECK( memory.Chosen( board ) == VIATYPE::MICROVIA );
    BOOST_CHECK( !memory.Chosen( other ) );

    // Going back to through is a choice like any other
    memory.Choose( board, VIATYPE::THROUGH );
    BOOST_CHECK( memory.Chosen( board ) == VIATYPE::THROUGH );
}


BOOST_AUTO_TEST_SUITE_END()


namespace
{

/// A four-layer board whose rules give a via on In2.Cu and a micro via their own sizes
struct SIZED_BOARD
{
    SIZED_BOARD()
    {
        m_board.SetCopperLayerCount( 4 );

        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();
        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );

        m_rulesFile = wxFileName( wxFileName::CreateTempFileName( wxS( "via_type_choice" ) ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxS( "(version 1)\n"
                             "(rule micro (condition \"A.Via_Type == 'Micro'\")\n"
                             "  (constraint via_diameter (opt 0.3mm)) (constraint hole_size (opt 0.15mm)))\n"
                             "(rule inner (layer \"In2.Cu\") (condition \"A.Via_Type != 'Micro'\")\n"
                             "  (constraint via_diameter (opt 0.9mm)) (constraint hole_size (opt 0.5mm)))\n" ) );
        }

        bds.m_DRCEngine->InitEngine( m_rulesFile );
    }

    ~SIZED_BOARD()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    BOARD      m_board;
    wxFileName m_rulesFile;
};


int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}

} // namespace


BOOST_FIXTURE_TEST_SUITE( ViaTypeSizes, SIZED_BOARD )


// A route on In2.Cu going down to B.Cu: the rules are judged on In2.Cu for every type, so the through via takes the
// inner layer's sizes, the micro via its own, and a full round of 6 gives the via back the sizes it began with
BOOST_AUTO_TEST_CASE( AFullRoundOfSixRestoresTheSizes )
{
    const VIA_LAYER_CHANGE change{ In2_Cu, In2_Cu, B_Cu };
    const TYPES            types = { VIATYPE::THROUGH, VIATYPE::BLIND, VIATYPE::MICROVIA };

    const VIA_SIZES start = ViaSizesForType( m_board, VIATYPE::THROUGH, change, nullptr );

    BOOST_CHECK_EQUAL( start.diameter, mm( 0.9 ) );
    BOOST_CHECK_EQUAL( start.drill, mm( 0.5 ) );

    VIATYPE   type = VIATYPE::THROUGH;
    VIA_SIZES sizes = start;

    for( size_t step = 0; step < types.size(); ++step )
    {
        type = NextViaType( types, type );
        sizes = ViaSizesForType( m_board, type, change, nullptr );

        if( type == VIATYPE::MICROVIA )
        {
            BOOST_CHECK_EQUAL( sizes.diameter, mm( 0.3 ) );
            BOOST_CHECK_EQUAL( sizes.drill, mm( 0.15 ) );
        }
    }

    BOOST_CHECK( type == VIATYPE::THROUGH );
    BOOST_CHECK( sizes == start );
}


BOOST_AUTO_TEST_SUITE_END()

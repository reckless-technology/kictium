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

#include <memory>
#include <optional>
#include <set>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <lset.h>
#include <netinfo.h>
#include <widgets/pour_placement_rows.h>
#include <zone.h>
#include <zone_settings.h>

// The rows a paused polygon pour shows above its fill rows (#861): Net, Layer and Name, which read and write the pour
// under way and what the next pour takes.

namespace
{
const DOCUMENT_PROPERTY& row( const DOCUMENT_PROPERTIES& aRows, const wxString& aKey )
{
    for( const DOCUMENT_PROPERTY& candidate : aRows )
    {
        if( candidate.key == aKey )
            return candidate;
    }

    BOOST_FAIL( "no row " + aKey.ToStdString() );
    return aRows.front();
}


struct FIXTURE
{
    BOARD board;

    /// Nets taken off the board, which the caller of BOARD::Remove owns; they outlive the pour that may point at one
    std::vector<std::unique_ptr<NETINFO_ITEM>> removedNets;

    std::unique_ptr<ZONE> pour; ///< the pour under way, once its first corner is placed
    bool                  isPourPlaced = false;
    std::set<int>         highlightedNets;
    std::optional<int>    chosenNet;
    PCB_LAYER_ID          activeLayer = F_Cu;
    PCB_LAYER_ID          layer = F_Cu;
    wxString              name = wxS( "Polygon Pour 3" );
    ZONE_SETTINGS         fill;
    int                   vcc = 0;
    int                   gnd = 0;
    int                   signal = 0;

    FIXTURE()
    {
        board.SetCopperLayerCount( 4 );
        board.SetEnabledLayers( board.GetEnabledLayers() | LSET::AllCuMask( 4 ) );

        // Added out of order of name, which is the order the Net choices take
        vcc = addNet( wxS( "VCC" ) );
        gnd = addNet( wxS( "GND" ) );
        signal = addNet( wxS( "SIG" ) );

        pour = std::make_unique<ZONE>( &board );
        pour->SetLayer( In1_Cu );
        pour->SetZoneName( wxS( "Placed" ) );
        pour->SetNetCode( signal );
    }

    int addNet( const wxString& aName )
    {
        NETINFO_ITEM* net = new NETINFO_ITEM( &board, aName );
        board.Add( net );
        return net->GetNetCode();
    }

    /// Take the net \a aNetCode off the board, as Update PCB from Schematic does
    void removeNet( int aNetCode )
    {
        NETINFO_ITEM* net = board.FindNet( aNetCode );
        BOOST_REQUIRE( net );
        board.Remove( net );
        removedNets.emplace_back( net );
    }

    /// Leave the board with \a aCount copper layers, as Board Setup does
    void setCopperLayers( int aCount )
    {
        board.SetCopperLayerCount( aCount );
        board.SetEnabledLayers( ( board.GetEnabledLayers() & ~LSET::AllCuMask() ) | LSET::AllCuMask( aCount ) );
    }

    POUR_PLACEMENT_STORES Stores()
    {
        POUR_PLACEMENT_STORES stores;
        stores.pourBeingPlaced = [this]()
        {
            return isPourPlaced ? pour.get() : nullptr;
        };
        stores.highlightedNets = [this]()
        {
            return highlightedNets;
        };
        stores.chosenNet = &chosenNet;
        stores.activeLayer = [this]()
        {
            return activeLayer;
        };
        stores.setActiveLayer = [this]( PCB_LAYER_ID aLayer )
        {
            activeLayer = aLayer;
        };
        stores.layer = &layer;
        stores.name = &name;
        stores.fill.draft = &fill;
        stores.fill.changed = []()
        {
        };
        stores.fill.formatLength = []( long long aLength )
        {
            return wxString::Format( wxS( "%lld" ), aLength );
        };
        stores.fill.formatArea = []( long long aArea )
        {
            return wxString::Format( wxS( "%lld" ), aArea );
        };
        stores.fill.parseArea = []( const wxString& ) -> std::optional<long long>
        {
            return 0;
        };
        stores.fill.arcApproximation = []()
        {
            return wxString( wxS( "0.005 mm" ) );
        };

        return stores;
    }

    DOCUMENT_PROPERTIES Rows() { return BuildPourPlacementRows( PourPlacementChoices( board ), Stores() ); }
};


std::vector<wxString> strings( const wxArrayString& aStrings )
{
    return std::vector<wxString>( aStrings.begin(), aStrings.end() );
}
} // namespace


BOOST_FIXTURE_TEST_SUITE( PourPlacementRows, FIXTURE )


BOOST_AUTO_TEST_CASE( TheChoicesAreNoNetThenTheNetsByNameAndTheCopperLayersFrontToBack )
{
    POUR_PLACEMENT_CHOICES choices = PourPlacementChoices( board );

    const std::vector<int>      netCodes = { NETINFO_LIST::UNCONNECTED, gnd, signal, vcc };
    const std::vector<wxString> netNames = { wxS( "No Net" ), wxS( "GND" ), wxS( "SIG" ), wxS( "VCC" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( choices.netCodes.begin(), choices.netCodes.end(), netCodes.begin(), netCodes.end() );
    const std::vector<wxString> shownNets = strings( choices.netNames );
    BOOST_CHECK_EQUAL_COLLECTIONS( shownNets.begin(), shownNets.end(), netNames.begin(), netNames.end() );

    const std::vector<PCB_LAYER_ID> layers = { F_Cu, In1_Cu, In2_Cu, B_Cu };
    BOOST_CHECK_EQUAL_COLLECTIONS( choices.layers.begin(), choices.layers.end(), layers.begin(), layers.end() );
    std::vector<wxString> layerNames;

    for( PCB_LAYER_ID layerId : layers )
        layerNames.push_back( board.GetLayerName( layerId ) );

    const std::vector<wxString> shownLayers = strings( choices.layerNames );
    BOOST_CHECK_EQUAL_COLLECTIONS( shownLayers.begin(), shownLayers.end(), layerNames.begin(), layerNames.end() );
}


BOOST_AUTO_TEST_CASE( TheRowsAreNetLayerAndNameThenTheFillRowsInOneGroup )
{
    DOCUMENT_PROPERTIES rows = Rows();

    BOOST_REQUIRE_GT( rows.size(), 4u );
    BOOST_CHECK( rows[0].key == POUR_PLACEMENT_KEYS::NET );
    BOOST_CHECK( rows[1].key == POUR_PLACEMENT_KEYS::LAYER );
    BOOST_CHECK( rows[2].key == POUR_PLACEMENT_KEYS::NAME );
    BOOST_CHECK( rows[3].key == POUR_FILL_KEYS::FILL_STYLE );
    BOOST_CHECK( rows[0].label == wxS( "Net" ) );
    BOOST_CHECK( rows[1].label == wxS( "Layer" ) );
    BOOST_CHECK( rows[2].label == wxS( "Name" ) );
    BOOST_CHECK( rows[2].kind == DOCUMENT_PROPERTY::KIND::TEXT );

    for( const DOCUMENT_PROPERTY& candidate : rows )
        BOOST_CHECK( candidate.group == wxS( "Polygon Pour" ) );

    BOOST_CHECK( PourDefaultName() == wxS( "Polygon Pour" ) );
}


BOOST_AUTO_TEST_CASE( TheNetShownIsThePoursThenTheChosenThenTheHighlightedThenNoNet )
{
    DOCUMENT_PROPERTIES      rows = Rows();
    const DOCUMENT_PROPERTY& net = row( rows, POUR_PLACEMENT_KEYS::NET );

    // Choices: No Net, GND, SIG, VCC
    BOOST_CHECK_EQUAL( net.getIndex(), 0 );

    highlightedNets = { vcc, gnd };
    BOOST_CHECK_EQUAL( net.getIndex(), gnd < vcc ? 1 : 3 );

    chosenNet = vcc;
    BOOST_CHECK_EQUAL( net.getIndex(), 3 );

    isPourPlaced = true;
    BOOST_CHECK_EQUAL( net.getIndex(), 2 );

    BOOST_CHECK_EQUAL( PourPlacementNet( nullptr, std::nullopt, {} ), NETINFO_LIST::UNCONNECTED );
    BOOST_CHECK_EQUAL( PourPlacementNet( nullptr, std::nullopt, { signal, vcc } ), std::min( signal, vcc ) );
    BOOST_CHECK_EQUAL( PourPlacementNet( nullptr, gnd, { signal } ), gnd );
    BOOST_CHECK_EQUAL( PourPlacementNet( pour.get(), gnd, { vcc } ), signal );
}


BOOST_AUTO_TEST_CASE( ChoosingANetSetsTheNextPoursAndThePourUnderWay )
{
    DOCUMENT_PROPERTIES      rows = Rows();
    const DOCUMENT_PROPERTY& net = row( rows, POUR_PLACEMENT_KEYS::NET );

    // Before the first corner, only what the next pour takes
    net.setIndex( 1 );
    BOOST_REQUIRE( chosenNet.has_value() );
    BOOST_CHECK_EQUAL( *chosenNet, gnd );
    BOOST_CHECK_EQUAL( pour->GetNetCode(), signal );

    isPourPlaced = true;
    net.setIndex( 3 );
    BOOST_CHECK_EQUAL( *chosenNet, vcc );
    BOOST_CHECK_EQUAL( pour->GetNetCode(), vcc );

    // An index out of range changes nothing
    net.setIndex( -1 );
    net.setIndex( 4 );
    BOOST_CHECK_EQUAL( *chosenNet, vcc );
    BOOST_CHECK_EQUAL( pour->GetNetCode(), vcc );
}


BOOST_AUTO_TEST_CASE( ChoosingALayerSetsTheEditorsLayerTheNextPoursAndThePourUnderWay )
{
    DOCUMENT_PROPERTIES      rows = Rows();
    const DOCUMENT_PROPERTY& layerRow = row( rows, POUR_PLACEMENT_KEYS::LAYER );

    // Choices: F.Cu, In1.Cu, In2.Cu, B.Cu; the row shows the editor's current layer
    BOOST_CHECK_EQUAL( layerRow.getIndex(), 0 );
    activeLayer = B_Cu;
    BOOST_CHECK_EQUAL( layerRow.getIndex(), 3 );

    layerRow.setIndex( 2 );
    BOOST_CHECK_EQUAL( activeLayer, In2_Cu );
    BOOST_CHECK_EQUAL( layer, In2_Cu );
    BOOST_CHECK_EQUAL( pour->GetLayer(), In1_Cu );

    isPourPlaced = true;
    layerRow.setIndex( 0 );
    BOOST_CHECK_EQUAL( activeLayer, F_Cu );
    BOOST_CHECK_EQUAL( layer, F_Cu );
    BOOST_CHECK_EQUAL( pour->GetLayer(), F_Cu );

    layerRow.setIndex( 4 );
    BOOST_CHECK_EQUAL( activeLayer, F_Cu );
    BOOST_CHECK_EQUAL( layer, F_Cu );
}


BOOST_AUTO_TEST_CASE( TheNameIsThePoursOnceItIsPlacedElseTheNextPours )
{
    DOCUMENT_PROPERTIES      rows = Rows();
    const DOCUMENT_PROPERTY& nameRow = row( rows, POUR_PLACEMENT_KEYS::NAME );

    BOOST_CHECK( nameRow.getText() == wxS( "Polygon Pour 3" ) );
    nameRow.setText( wxS( "Ground plane" ) );
    BOOST_CHECK( name == wxS( "Ground plane" ) );
    BOOST_CHECK( pour->GetZoneName() == wxS( "Placed" ) );

    isPourPlaced = true;
    BOOST_CHECK( nameRow.getText() == wxS( "Placed" ) );
    nameRow.setText( wxS( "Shield" ) );
    BOOST_CHECK( name == wxS( "Shield" ) );
    BOOST_CHECK( pour->GetZoneName() == wxS( "Shield" ) );
}


// A paused pour's rows are built again from the board at each refresh (#906): a net or a copper layer added or removed
// while paused, by Update PCB from Schematic or Board Setup, shows in the choices
BOOST_AUTO_TEST_CASE( RowsBuiltAgainFollowTheBoardsNetsAndLayers )
{
    const int ground2 = addNet( wxS( "GND2" ) );
    removeNet( vcc );
    setCopperLayers( 2 );

    DOCUMENT_PROPERTIES rows = Rows();

    const std::vector<wxString> netNames = { wxS( "No Net" ), wxS( "GND" ), wxS( "GND2" ), wxS( "SIG" ) };
    BOOST_CHECK( strings( row( rows, POUR_PLACEMENT_KEYS::NET ).choices ) == netNames );
    BOOST_CHECK_EQUAL( row( rows, POUR_PLACEMENT_KEYS::LAYER ).choices.size(), 2u );

    // A choice picks the net it names in the list as it is now
    row( rows, POUR_PLACEMENT_KEYS::NET ).setIndex( 2 );
    BOOST_REQUIRE( chosenNet.has_value() );
    BOOST_CHECK_EQUAL( *chosenNet, ground2 );
}


// What a paused pour has chosen stays on the board (#906): a net the board no longer has becomes No Net, a layer that
// is no longer a copper layer becomes the first, and the pour under way follows, so it never takes either
BOOST_AUTO_TEST_CASE( AChoiceTheBoardNoLongerHasFallsBack )
{
    isPourPlaced = true;
    chosenNet = signal;
    layer = In1_Cu;

    // Still on the board: nothing changes
    BOOST_CHECK( !KeepPourPlacementOnBoard( PourPlacementChoices( board ), Stores() ) );
    BOOST_CHECK_EQUAL( *chosenNet, signal );
    BOOST_CHECK_EQUAL( layer, In1_Cu );
    BOOST_CHECK_EQUAL( pour->GetNetCode(), signal );
    BOOST_CHECK_EQUAL( pour->GetLayer(), In1_Cu );

    // The net goes: No Net, for the next pour and the pour under way; the layer stays
    removeNet( signal );
    BOOST_CHECK( KeepPourPlacementOnBoard( PourPlacementChoices( board ), Stores() ) );
    BOOST_CHECK_EQUAL( *chosenNet, NETINFO_LIST::UNCONNECTED );
    BOOST_CHECK_EQUAL( pour->GetNetCode(), NETINFO_LIST::UNCONNECTED );
    BOOST_CHECK_EQUAL( layer, In1_Cu );
    BOOST_CHECK_EQUAL( pour->GetLayer(), In1_Cu );

    // The inner layers go: the first copper layer, for both
    setCopperLayers( 2 );
    BOOST_CHECK( KeepPourPlacementOnBoard( PourPlacementChoices( board ), Stores() ) );
    BOOST_CHECK_EQUAL( layer, F_Cu );
    BOOST_CHECK_EQUAL( pour->GetLayer(), F_Cu );

    // Already on the board: nothing more to do
    BOOST_CHECK( !KeepPourPlacementOnBoard( PourPlacementChoices( board ), Stores() ) );

    // Nothing chosen yet keeps nothing chosen: the net shown then is the highlighted one's, or No Net
    chosenNet.reset();
    isPourPlaced = false;
    BOOST_CHECK( !KeepPourPlacementOnBoard( PourPlacementChoices( board ), Stores() ) );
    BOOST_CHECK( !chosenNet.has_value() );
}


BOOST_AUTO_TEST_SUITE_END()

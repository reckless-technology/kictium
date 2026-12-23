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
 * The base PROPERTIES_PANEL routes the grid's change events itself (#921): an edit of a document row is applied by the
 * panel and never reaches a subclass's valueChanging() or valueChanged(), which see only a selection's edits; and a
 * paused placement's rows and title take the document's place while one is shown. Tab and Shift+Tab step between the
 * rows (#917). The panel is built on a frame that is never shown, under the window test's application; the suite skips
 * under GTK, which the test program starts without a display.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <eda_base_frame.h>
#include <eda_item.h>
#include <frame_type.h>
#include <key_router.h>
#include <tool/selection.h>
#include <widgets/document_properties.h>
#include <widgets/placement_properties.h>
#include <widgets/properties_panel.h>

#include <optional>

#include <wx/propgrid/propgrid.h>
#include <wx/stattext.h>
#include <wx/variant.h>

namespace
{
/// A window can be made: not under GTK, which the test program starts wx without (it skips there)
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


class ROUTING_TEST_ITEM : public EDA_ITEM
{
public:
    ROUTING_TEST_ITEM() :
            EDA_ITEM( NOT_USED )
    {
    }

    wxString  GetClass() const override { return wxT( "ROUTING_TEST_ITEM" ); }
    EDA_ITEM* Clone() const override { return new ROUTING_TEST_ITEM(); }
};


/// The least frame a panel can be built on: it has no canvas
class ROUTING_TEST_FRAME : public EDA_BASE_FRAME
{
public:
    ROUTING_TEST_FRAME() :
            EDA_BASE_FRAME( nullptr, FRAME_PCB_EDITOR, wxT( "Routing test" ), wxDefaultPosition, wxSize( 400, 600 ),
                            wxDEFAULT_FRAME_STYLE, wxT( "RoutingTestFrame" ), nullptr, unityScale )
    {
    }

    wxWindow* GetToolCanvas() const override { return nullptr; }
};


/// A panel whose document has one switch, or no rows, recording what reaches its handlers
class ROUTING_TEST_PANEL : public PROPERTIES_PANEL
{
public:
    explicit ROUTING_TEST_PANEL( EDA_BASE_FRAME* aFrame ) :
            PROPERTIES_PANEL( aFrame, aFrame )
    {
    }

    void UpdateData() override { rebuildProperties( m_selection ); }

    wxPGProperty* createPGProperty( const PROPERTY_BASE* aProperty [[maybe_unused]] ) const override { return nullptr; }

    wxString CaptionText() const { return m_caption->GetLabel(); }

    wxPGProperty* GridRow( const wxString& aName ) const { return m_grid->GetPropertyByName( aName ); }

    using PROPERTIES_PANEL::doesClaimKey;
    using PROPERTIES_PANEL::stepRow;

    void     SelectRow( const wxString& aName ) { m_grid->SelectProperty( GridRow( aName ) ); }
    void     SelectNoRow() { m_grid->ClearSelection(); }
    wxString SelectedRow() const
    {
        return m_grid->GetSelectedProperty() ? m_grid->GetSelectedProperty()->GetName() : wxString();
    }

    SELECTION           m_selection;
    bool                m_hasDocumentRows = true;
    std::optional<bool> m_documentSwitchSet;
    int                 m_selectionChangingCount = 0;
    int                 m_selectionChangedCount = 0;

protected:
    DOCUMENT_PROPERTIES documentProperties() override
    {
        if( !m_hasDocumentRows )
            return {};

        return { DOCUMENT_PROPERTY::Bool(
                wxT( "Document" ), wxT( "document.switch" ), wxT( "Switch" ),
                []()
                {
                    return false;
                },
                [this]( bool aIsOn )
                {
                    m_documentSwitchSet = aIsOn;
                } ) };
    }

    wxString documentTitle() override { return wxT( "Document" ); }

    void valueChanging( wxPropertyGridEvent& aEvent [[maybe_unused]] ) override { m_selectionChangingCount++; }
    void valueChanged( wxPropertyGridEvent& aEvent [[maybe_unused]] ) override { m_selectionChangedCount++; }
};


/// The window test's application comes first and goes last: its idle processing deletes the destroyed windows
struct ROUTING_FIXTURE : public KI_TEST::WINDOW_APP_FIXTURE
{
    ROUTING_FIXTURE() :
            m_frame( new ROUTING_TEST_FRAME() ),
            m_panel( new ROUTING_TEST_PANEL( m_frame ) )
    {
    }

    ~ROUTING_FIXTURE()
    {
        // The panel unbinds from the frame as it goes, so it goes first; heap-allocated and released with Destroy():
        // deleting a top-level window here, with no event loop, crashes
        m_panel->Destroy();
        m_frame->Destroy();
    }

    /// Send the grid's event of \a aType for the row \a aRow (none for a selection's), carrying \a aValue
    void sendGridEvent( wxEventType aType, wxPGProperty* aRow, const wxVariant& aValue )
    {
        wxPropertyGridEvent event( aType );
        event.SetProperty( aRow );
        event.SetPropertyValue( aValue );
        m_panel->GetEventHandler()->ProcessEvent( event );
    }

    ROUTING_TEST_FRAME* m_frame;
    ROUTING_TEST_PANEL* m_panel;
    ROUTING_TEST_ITEM   m_item;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( PropertiesPanelRouting, ROUTING_FIXTURE,
                          *boost::unit_test::precondition( canRunDisplayTests ) )


BOOST_AUTO_TEST_CASE( ADocumentEditIsAppliedByThePanel )
{
    m_panel->UpdateData();
    BOOST_REQUIRE( m_panel->ShowsDocumentProperties() );

    wxPGProperty* row = m_panel->GridRow( wxT( "document.switch" ) );
    BOOST_REQUIRE( row );

    sendGridEvent( wxEVT_PG_CHANGING, row, wxVariant( true ) );
    sendGridEvent( wxEVT_PG_CHANGED, row, wxVariant( true ) );

    BOOST_CHECK( m_panel->m_documentSwitchSet == std::optional<bool>( true ) );
    BOOST_CHECK_EQUAL( m_panel->m_selectionChangingCount, 0 );
    BOOST_CHECK_EQUAL( m_panel->m_selectionChangedCount, 0 );
}


BOOST_AUTO_TEST_CASE( ASelectionEditReachesTheSubclass )
{
    m_panel->m_selection.Add( &m_item );
    m_panel->UpdateData();
    BOOST_REQUIRE( !m_panel->ShowsDocumentProperties() );

    sendGridEvent( wxEVT_PG_CHANGING, nullptr, wxVariant( true ) );
    sendGridEvent( wxEVT_PG_CHANGED, nullptr, wxVariant( true ) );

    BOOST_CHECK_EQUAL( m_panel->m_selectionChangingCount, 1 );
    BOOST_CHECK_EQUAL( m_panel->m_selectionChangedCount, 1 );
    BOOST_CHECK( !m_panel->m_documentSwitchSet );

    m_panel->m_selection.Clear();
}


BOOST_AUTO_TEST_CASE( ADocumentWithNoRowsLeavesTheDocumentMode )
{
    m_panel->UpdateData();
    BOOST_REQUIRE( m_panel->ShowsDocumentProperties() );
    BOOST_REQUIRE( m_panel->GridRow( wxT( "document.switch" ) ) );

    // Nothing is selected, and now the document has nothing to show either
    m_panel->m_hasDocumentRows = false;
    m_panel->UpdateData();

    BOOST_CHECK( !m_panel->ShowsDocumentProperties() );
    BOOST_CHECK( !m_panel->GridRow( wxT( "document.switch" ) ) );
    BOOST_CHECK( !m_panel->FindDocumentProperty( wxT( "document.switch" ) ) );

    // The rows come back with the document's
    m_panel->m_hasDocumentRows = true;
    m_panel->UpdateData();

    BOOST_CHECK( m_panel->ShowsDocumentProperties() );
    BOOST_CHECK( m_panel->GridRow( wxT( "document.switch" ) ) );
}


BOOST_AUTO_TEST_CASE( APlacementTakesTheDocumentsPlace )
{
    int buildCount = 0;

    m_panel->ShowPlacementProperties( wxT( "Placing" ),
                                      [&buildCount]() -> DOCUMENT_PROPERTIES
                                      {
                                          buildCount++;
                                          return { DOCUMENT_PROPERTY::Info( wxT( "Placement" ), wxT( "placement.info" ),
                                                                            wxT( "Corners" ),
                                                                            []()
                                                                            {
                                                                                return wxString( wxT( "4" ) );
                                                                            } ) };
                                      } );

    BOOST_REQUIRE( m_panel->ShowsDocumentProperties() );
    BOOST_CHECK( m_panel->IsShowingPlacementProperties() );
    BOOST_CHECK_EQUAL( m_panel->CaptionText(), wxString( wxT( "Placing" ) ) );
    BOOST_CHECK( m_panel->FindDocumentProperty( wxT( "placement.info" ) ) );
    BOOST_CHECK( !m_panel->FindDocumentProperty( wxT( "document.switch" ) ) );

    // Built again at each refresh, so its rows follow the document (#906)
    int builtBeforeRefresh = buildCount;
    m_panel->RefreshDocumentProperties();
    BOOST_CHECK_GT( buildCount, builtBeforeRefresh );

    m_panel->HidePlacementProperties();

    BOOST_CHECK( !m_panel->IsShowingPlacementProperties() );
    BOOST_CHECK_EQUAL( m_panel->CaptionText(), wxString( wxT( "Document" ) ) );
    BOOST_CHECK( m_panel->FindDocumentProperty( wxT( "document.switch" ) ) );
    BOOST_CHECK( !m_panel->FindDocumentProperty( wxT( "placement.info" ) ) );
}


/**
 * Three switches, with a row to read only ahead of the last one.
 */
DOCUMENT_PROPERTIES rowsToStep()
{
    const auto aSwitch = []( const wxString& aId )
    {
        return DOCUMENT_PROPERTY::Bool(
                wxT( "Rows" ), aId, aId,
                []()
                {
                    return false;
                },
                []( bool )
                {
                } );
    };

    return { aSwitch( wxT( "rows.first" ) ), aSwitch( wxT( "rows.second" ) ),
             DOCUMENT_PROPERTY::Info( wxT( "Rows" ), wxT( "rows.info" ), wxT( "Corners" ),
                                      []()
                                      {
                                          return wxString( wxT( "4" ) );
                                      } ),
             aSwitch( wxT( "rows.last" ) ) };
}


const KEY_PRESS TAB_KEY = { .keyCode = WXK_TAB };
const KEY_PRESS SHIFT_TAB_KEY = { .keyCode = WXK_TAB, .isShiftDown = true };


BOOST_AUTO_TEST_CASE( TabStepsBetweenTheRowsAndWrapsAround )
{
    m_panel->ShowPlacementProperties( wxT( "Rows" ), rowsToStep );
    BOOST_REQUIRE( m_panel->GridRow( wxT( "rows.last" ) ) );

    // With no row selected, each key starts at its end
    m_panel->SelectNoRow();
    BOOST_CHECK( m_panel->doesClaimKey( TAB_KEY ) );
    m_panel->stepRow( true );
    BOOST_CHECK_EQUAL( m_panel->SelectedRow(), wxString( wxT( "rows.first" ) ) );

    m_panel->SelectNoRow();
    m_panel->stepRow( false );
    BOOST_CHECK_EQUAL( m_panel->SelectedRow(), wxString( wxT( "rows.last" ) ) );

    // Past the row that is only read, both ways
    m_panel->SelectRow( wxT( "rows.second" ) );
    m_panel->stepRow( true );
    BOOST_CHECK_EQUAL( m_panel->SelectedRow(), wxString( wxT( "rows.last" ) ) );
    m_panel->stepRow( false );
    BOOST_CHECK_EQUAL( m_panel->SelectedRow(), wxString( wxT( "rows.second" ) ) );

    // Tab on the last row goes to the first, and Shift+Tab on the first to the last
    m_panel->SelectRow( wxT( "rows.last" ) );
    BOOST_CHECK( m_panel->doesClaimKey( TAB_KEY ) );
    m_panel->stepRow( true );
    BOOST_CHECK_EQUAL( m_panel->SelectedRow(), wxString( wxT( "rows.first" ) ) );

    BOOST_CHECK( m_panel->doesClaimKey( SHIFT_TAB_KEY ) );
    m_panel->stepRow( false );
    BOOST_CHECK_EQUAL( m_panel->SelectedRow(), wxString( wxT( "rows.last" ) ) );
}


BOOST_AUTO_TEST_CASE( ThePanelClaimsOnlyTabAndOnlyWithARowToStepTo )
{
    m_panel->UpdateData();
    BOOST_REQUIRE( m_panel->GridRow( wxT( "document.switch" ) ) );

    BOOST_CHECK( m_panel->doesClaimKey( TAB_KEY ) );
    BOOST_CHECK( m_panel->doesClaimKey( SHIFT_TAB_KEY ) );

    for( const KEY_PRESS& key :
         { KEY_PRESS{ .keyCode = WXK_TAB, .isCtrlDown = true }, KEY_PRESS{ .keyCode = WXK_TAB, .isAltDown = true },
           KEY_PRESS{ .keyCode = WXK_TAB, .isPhysicalCtrlDown = true }, KEY_PRESS{ .keyCode = WXK_RETURN },
           KEY_PRESS{ .keyCode = WXK_DOWN } } )
    {
        BOOST_CHECK( !m_panel->doesClaimKey( key ) );
    }

    // An empty grid leaves both keys to the frame
    m_panel->m_hasDocumentRows = false;
    m_panel->UpdateData();

    BOOST_CHECK( !m_panel->doesClaimKey( TAB_KEY ) );
    BOOST_CHECK( !m_panel->doesClaimKey( SHIFT_TAB_KEY ) );
}


BOOST_AUTO_TEST_SUITE_END()

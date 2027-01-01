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

#include "pcb_layer_tab_bar.h"

#include <algorithm>

#include <wx/bitmap.h>
#include <wx/dcbuffer.h>
#include <wx/dcmemory.h>
#include <wx/menu.h>
#include <wx/settings.h>
#include <wx/translation.h>

#include <board.h>
#include <pcb_base_edit_frame.h>
#include <pcb_draw_panel_gal.h>
#include <pcb_edit_frame.h>
#include <pcbnew_settings.h>
#include <tool/tool_manager.h>
#include <tools/pcb_actions.h>
#include <settings/color_settings.h>
#include <widgets/appearance_controls.h>
#include <widgets/pcb_layer_tab_bar_model.h>
#include <wx/intl.h>


namespace
{
enum MENU_ID
{
    ID_HIDE_THIS_LAYER = wxID_HIGHEST + 4200,
    ID_HIGHLIGHT_THIS_LAYER,
    ID_SHOW_ALL_LAYERS,
    ID_SHOW_ONLY_COPPER_LAYERS,
    ID_HIDE_SET_FIRST,
    ID_HIDE_SET_LAST = ID_HIDE_SET_FIRST + 15,
    ID_SHOW_SET_FIRST,
    ID_SHOW_SET_LAST = ID_SHOW_SET_FIRST + 15,
    ID_LAYER_STACK_MANAGER,
    ID_CONFIGURE_DRILL_SYMBOLS,
    ID_LAYER_DRAWING_ORDER,
    ID_SHOW_TAB_BAR,
    ID_ELECTRICAL_BOXES,
    ID_MECHANICAL_BOXES,
    ID_OTHER_BOXES,
    ID_BOLD_CURRENT,
    ID_NAMES_SHORT,
    ID_NAMES_MEDIUM,
    ID_NAMES_LONG,
    ID_SHOW_LAYER_NUMBERS,
    ID_FLIPPED,
    ID_PRESET_FIRST,
    ID_PRESET_LAST = ID_PRESET_FIRST + 255
};


double luminance( const wxColour& aColor )
{
    return ( 0.2126 * aColor.Red() + 0.7152 * aColor.Green() + 0.0722 * aColor.Blue() ) / 255.0;
}


wxColour blend( const wxColour& aFrom, const wxColour& aTo, double aAmount )
{
    auto mix = []( int aFromChannel, int aToChannel, double aWeight )
    {
        return static_cast<unsigned char>( aFromChannel + ( aToChannel - aFromChannel ) * aWeight + 0.5 );
    };

    return wxColour( mix( aFrom.Red(), aTo.Red(), aAmount ), mix( aFrom.Green(), aTo.Green(), aAmount ),
                     mix( aFrom.Blue(), aTo.Blue(), aAmount ) );
}
} // namespace


PCB_LAYER_TAB_BAR::PCB_LAYER_TAB_BAR( PCB_BASE_EDIT_FRAME* aFrame ) :
        wxPanel( aFrame, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE ),
        m_frame( aFrame ),
        m_scrollOffset( 0 ),
        m_menuLayer( UNDEFINED_LAYER )
{
    SetName( wxS( "LayerTabBar" ) );
    SetBackgroundStyle( wxBG_STYLE_PAINT );

    Bind( wxEVT_PAINT, &PCB_LAYER_TAB_BAR::onPaint, this );
    Bind( wxEVT_SIZE, &PCB_LAYER_TAB_BAR::onSize, this );
    Bind( wxEVT_LEFT_DOWN, &PCB_LAYER_TAB_BAR::onLeftDown, this );
    Bind( wxEVT_RIGHT_DOWN, &PCB_LAYER_TAB_BAR::onRightDown, this );
    Bind( wxEVT_MOUSEWHEEL, &PCB_LAYER_TAB_BAR::onMouseWheel, this );
    Bind( wxEVT_MENU, &PCB_LAYER_TAB_BAR::onMenuCommand, this, ID_HIDE_THIS_LAYER, ID_PRESET_LAST );
}


wxSize PCB_LAYER_TAB_BAR::DoGetBestSize() const
{
    wxClientDC dc( const_cast<PCB_LAYER_TAB_BAR*>( this ) );
    dc.SetFont( GetFont().Bold() );

    return wxSize( FromDIP( 240 ), dc.GetCharHeight() + FromDIP( 14 ) );
}


bool PCB_LAYER_TAB_BAR::hasColorBox( PCB_LAYER_ID aLayer ) const
{
    const PCB_VIEWERS_SETTINGS_BASE* settings = m_frame->GetViewerSettingsBase();

    if( !settings )
        return true;

    switch( LayerTabGroup( aLayer ) )
    {
    case LAYER_TAB_GROUP::ELECTRICAL: return settings->m_IsElectricalTabBoxShown;
    case LAYER_TAB_GROUP::MECHANICAL: return settings->m_IsMechanicalTabBoxShown;
    case LAYER_TAB_GROUP::OTHER: return settings->m_IsOtherTabBoxShown;
    }

    return true;
}


bool PCB_LAYER_TAB_BAR::isCurrentNameBold() const
{
    const PCB_VIEWERS_SETTINGS_BASE* settings = m_frame->GetViewerSettingsBase();

    return !settings || settings->m_IsCurrentTabNameBold;
}


PCB_LAYER_TAB_BAR::LAYOUT PCB_LAYER_TAB_BAR::computeLayout() const
{
    LAYOUT layout;
    BOARD* board = m_frame->GetBoard();

    const wxSize client = GetClientSize();
    const int    edge = FromDIP( 6 );
    const int    arrowWidth = FromDIP( 18 );

    const int swatchSize = std::max( client.y - FromDIP( 8 ), FromDIP( 8 ) );
    layout.swatch = wxRect( edge, ( client.y - swatchSize ) / 2, swatchSize, swatchSize );

    const int tabsLeft = layout.swatch.GetRight() + 1 + FromDIP( 8 );

    if( !board )
    {
        layout.tabArea = wxRect( tabsLeft, 0, std::max( 0, client.x - tabsLeft - edge ), client.y );
        return layout;
    }

    wxClientDC dc( const_cast<PCB_LAYER_TAB_BAR*>( this ) );
    // Where the current name is bold, every tab is measured in bold so that making it active moves nothing
    dc.SetFont( isCurrentNameBold() ? GetFont().Bold() : GetFont() );

    const int tabPadding = FromDIP( 8 );
    const int chipSize = FromDIP( 10 );
    const int chipGap = FromDIP( 6 );
    const int tabTop = FromDIP( 3 );
    const int tabHeight = client.y - tabTop;

    const std::vector<PCB_LAYER_ID> order =
            LayerTabOrder( m_frame->GetAppearancePanel()->GetVisibleLayerSet(), board->GetEnabledLayers() );

    auto tabLabel = [&]( PCB_LAYER_ID aLayer )
    {
        const PCB_VIEWERS_SETTINGS_BASE* settings = m_frame->GetViewerSettingsBase();
        const bool                       isNumbered = settings && settings->m_IsLayerTabNumberShown;

        return LayerTabLabel( aLayer, board->GetLayerName( aLayer ),
                              LayerNameLengthFromSetting( settings ? settings->m_LayerTabNameLength : 2 ),
                              isNumbered ? LayerTabNumber( aLayer, board->GetEnabledLayers() ) : 0 );
    };

    int x = 0;

    for( PCB_LAYER_ID layer : order )
    {
        const wxString name = tabLabel( layer );
        const bool     isBoxed = hasColorBox( layer );
        const int      box = isBoxed ? chipSize + chipGap : 0;
        const int      width = tabPadding + box + dc.GetTextExtent( name ).x + tabPadding;

        layout.tabs.push_back( { layer, name, isBoxed, wxRect( x, tabTop, width, tabHeight ) } );
        x += width + FromDIP( 2 );
    }

    layout.contentWidth = x;

    const int available = client.x - tabsLeft - edge;
    layout.isOverflowing = layout.contentWidth > available;

    if( layout.isOverflowing )
    {
        layout.leftArrow = wxRect( tabsLeft, 0, arrowWidth, client.y );
        layout.rightArrow = wxRect( client.x - edge - arrowWidth, 0, arrowWidth, client.y );
        layout.tabArea = wxRect( layout.leftArrow.GetRight() + 1, 0,
                                 std::max( 0, layout.rightArrow.x - layout.leftArrow.GetRight() - 1 ), client.y );
    }
    else
    {
        layout.tabArea = wxRect( tabsLeft, 0, std::max( 0, available ), client.y );
    }

    return layout;
}


int PCB_LAYER_TAB_BAR::maxScrollOffset( const LAYOUT& aLayout ) const
{
    return std::max( 0, aLayout.contentWidth - aLayout.tabArea.width );
}


void PCB_LAYER_TAB_BAR::scrollBy( int aPixels )
{
    const LAYOUT layout = computeLayout();

    m_scrollOffset = std::clamp( m_scrollOffset + aPixels, 0, maxScrollOffset( layout ) );
    Refresh();
}


void PCB_LAYER_TAB_BAR::scrollActiveTabIntoView()
{
    const LAYOUT       layout = computeLayout();
    const PCB_LAYER_ID active = m_frame->GetActiveLayer();

    for( const TAB_SLOT& tab : layout.tabs )
    {
        if( tab.layer != active )
            continue;

        if( tab.rect.x < m_scrollOffset )
            m_scrollOffset = tab.rect.x;
        else if( tab.rect.GetRight() + 1 > m_scrollOffset + layout.tabArea.width )
            m_scrollOffset = tab.rect.GetRight() + 1 - layout.tabArea.width;

        break;
    }

    m_scrollOffset = std::clamp( m_scrollOffset, 0, maxScrollOffset( layout ) );
}


void PCB_LAYER_TAB_BAR::OnLayerStateChanged()
{
    scrollActiveTabIntoView();
    Refresh();
}


void PCB_LAYER_TAB_BAR::onSize( wxSizeEvent& aEvent )
{
    m_scrollOffset = std::clamp( m_scrollOffset, 0, maxScrollOffset( computeLayout() ) );
    aEvent.Skip();
}


void PCB_LAYER_TAB_BAR::onPaint( wxPaintEvent& )
{
    wxAutoBufferedPaintDC dc( this );

    const wxColour background = wxSystemSettings::GetColour( wxSYS_COLOUR_BTNFACE );
    const wxColour text = wxSystemSettings::GetColour( wxSYS_COLOUR_BTNTEXT );
    const bool     isDark = luminance( background ) < 0.5;

    // The active tab is lighter than the bar in light and dark themes alike, whatever the system colors are, but only
    // slightly in a dark theme so that the text on it stays easy to read
    wxColour activeBackground =
            isDark ? blend( background, text, 0.16 ) : wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOW );

    if( luminance( activeBackground ) <= luminance( background ) )
        activeBackground = background.ChangeLightness( 115 );

    const wxColour hairline = blend( background, text, 0.3 );

    dc.SetBackground( wxBrush( background ) );
    dc.Clear();

    const wxSize client = GetClientSize();
    dc.SetPen( wxPen( hairline ) );
    dc.DrawLine( 0, 0, client.x, 0 );

    const LAYOUT       layout = computeLayout();
    BOARD*             board = m_frame->GetBoard();
    COLOR_SETTINGS*    theme = m_frame->GetColorSettings();
    const PCB_LAYER_ID active = m_frame->GetActiveLayer();
    const int          chipSize = FromDIP( 10 );

    auto layerColor = [&]( PCB_LAYER_ID aLayer )
    {
        return theme->GetColor( aLayer ).WithAlpha( 1.0 ).ToColour();
    };

    // The swatch of the active layer
    if( board )
    {
        dc.SetPen( wxPen( text ) );
        dc.SetBrush( wxBrush( layerColor( active ) ) );
        dc.DrawRectangle( layout.swatch );
    }

    dc.SetFont( GetFont() );

    if( layout.isOverflowing )
    {
        auto drawArrow = [&]( const wxRect& aRect, bool aIsLeft, bool aIsEnabled )
        {
            const int     centerX = aRect.x + aRect.width / 2;
            const int     centerY = aRect.y + aRect.height / 2;
            const int     half = FromDIP( 4 );
            const int     direction = aIsLeft ? -1 : 1;
            const wxPoint points[3] = { wxPoint( centerX + direction * half, centerY ),
                                        wxPoint( centerX - direction * half, centerY - half ),
                                        wxPoint( centerX - direction * half, centerY + half ) };

            const wxColour arrowColor = aIsEnabled ? text : blend( background, text, 0.35 );
            dc.SetPen( wxPen( arrowColor ) );
            dc.SetBrush( wxBrush( arrowColor ) );
            dc.DrawPolygon( 3, points );
        };

        drawArrow( layout.leftArrow, true, m_scrollOffset > 0 );
        drawArrow( layout.rightArrow, false, m_scrollOffset < maxScrollOffset( layout ) );
    }

    dc.SetClippingRegion( layout.tabArea );

    for( const TAB_SLOT& tab : layout.tabs )
    {
        wxRect rect = tab.rect;
        rect.x += layout.tabArea.x - m_scrollOffset;

        if( rect.GetRight() < layout.tabArea.x || rect.x > layout.tabArea.GetRight() )
            continue;

        const bool isActive = tab.layer == active;

        if( isActive )
        {
            dc.SetPen( *wxTRANSPARENT_PEN );
            dc.SetBrush( wxBrush( activeBackground ) );
            dc.DrawRectangle( rect );

            // The underline is the luminance cue that does not depend on telling colors apart
            dc.SetBrush( wxBrush( text ) );
            dc.DrawRectangle( rect.x, rect.GetBottom() + 1 - FromDIP( 3 ), rect.width, FromDIP( 3 ) );
        }

        int nameX = rect.x + FromDIP( 8 );

        if( tab.hasColorBox )
        {
            dc.SetPen( wxPen( text ) );
            dc.SetBrush( wxBrush( layerColor( tab.layer ) ) );
            dc.DrawRectangle( nameX, rect.y + ( rect.height - chipSize ) / 2, chipSize, chipSize );
            nameX += chipSize + FromDIP( 6 );
        }

        dc.SetFont( isActive && isCurrentNameBold() ? GetFont().Bold() : GetFont() );
        dc.SetTextForeground( text );

        const wxSize extent = dc.GetTextExtent( tab.name );
        dc.DrawText( tab.name, nameX, rect.y + ( rect.height - extent.y ) / 2 );
    }

    dc.DestroyClippingRegion();
}


void PCB_LAYER_TAB_BAR::onLeftDown( wxMouseEvent& aEvent )
{
    const LAYOUT  layout = computeLayout();
    const wxPoint position = aEvent.GetPosition();

    if( layout.swatch.Contains( position ) )
    {
        showPresetsMenu();
        return;
    }

    if( layout.isOverflowing && layout.leftArrow.Contains( position ) )
    {
        scrollBy( -FromDIP( 120 ) );
        return;
    }

    if( layout.isOverflowing && layout.rightArrow.Contains( position ) )
    {
        scrollBy( FromDIP( 120 ) );
        return;
    }

    if( !layout.tabArea.Contains( position ) )
        return;

    for( const TAB_SLOT& tab : layout.tabs )
    {
        wxRect rect = tab.rect;
        rect.x += layout.tabArea.x - m_scrollOffset;

        if( rect.Contains( position ) )
        {
            m_frame->SetActiveLayer( tab.layer );
            m_frame->GetCanvas()->SetFocus();
            return;
        }
    }
}


void PCB_LAYER_TAB_BAR::onRightDown( wxMouseEvent& aEvent )
{
    const LAYOUT  layout = computeLayout();
    const wxPoint position = aEvent.GetPosition();

    PCB_LAYER_ID layer = UNDEFINED_LAYER;

    if( layout.tabArea.Contains( position ) )
    {
        for( const TAB_SLOT& tab : layout.tabs )
        {
            wxRect rect = tab.rect;
            rect.x += layout.tabArea.x - m_scrollOffset;

            if( rect.Contains( position ) )
                layer = tab.layer;
        }
    }

    showContextMenu( layer );
}


void PCB_LAYER_TAB_BAR::onMouseWheel( wxMouseEvent& aEvent )
{
    const int rotation = aEvent.GetWheelRotation();
    const int delta = std::max( 1, aEvent.GetWheelDelta() );

    // Wheel up scrolls toward the first tab
    scrollBy( -( rotation * FromDIP( 80 ) ) / delta );
}


void PCB_LAYER_TAB_BAR::appendPresets( wxMenu* aMenu )
{
    APPEARANCE_CONTROLS* appearance = m_frame->GetAppearancePanel();
    const wxString       current = appearance->GetActiveLayerPreset();

    m_menuPresetNames.clear();

    for( const auto& [name, label] : appearance->GetLayerPresetLabels() )
    {
        if( m_menuPresetNames.size() > ID_PRESET_LAST - ID_PRESET_FIRST )
            break;

        wxMenuItem* item =
                aMenu->AppendCheckItem( ID_PRESET_FIRST + static_cast<int>( m_menuPresetNames.size() ), label );
        item->Check( name == current );
        m_menuPresetNames.push_back( name );
    }
}


void PCB_LAYER_TAB_BAR::showPresetsMenu()
{
    wxMenu menu;
    appendPresets( &menu );

    m_menuLayer = UNDEFINED_LAYER;
    PopupMenu( &menu, wxPoint( 0, GetClientSize().y ) );
}


namespace
{
/// A small square in a layer's color for a menu item, outlined so that it shows on any menu background
wxBitmap swatchBitmap( wxWindow* aWindow, const wxColour& aColor )
{
    const int  size = aWindow->FromDIP( 14 );
    wxBitmap   bitmap( size, size );
    wxMemoryDC dc( bitmap );

    dc.SetBackground( wxBrush( wxSystemSettings::GetColour( wxSYS_COLOUR_MENU ) ) );
    dc.Clear();
    dc.SetPen( wxPen( wxSystemSettings::GetColour( wxSYS_COLOUR_MENUTEXT ) ) );
    dc.SetBrush( wxBrush( aColor ) );
    dc.DrawRectangle( 1, 1, size - 2, size - 2 );
    dc.SelectObject( wxNullBitmap );

    return bitmap;
}
} // namespace


void PCB_LAYER_TAB_BAR::showContextMenu( PCB_LAYER_ID aLayer )
{
    // The order is the one Altium Designer 21.7.2 has (capture round 5)
    wxMenu                     menu;
    BOARD*                     board = m_frame->GetBoard();
    PCB_VIEWERS_SETTINGS_BASE* settings = m_frame->GetViewerSettingsBase();
    const bool                 isBoardEditor = dynamic_cast<PCB_EDIT_FRAME*>( m_frame ) != nullptr;

    if( aLayer != UNDEFINED_LAYER && board )
    {
        const wxString layerName = board->GetLayerName( aLayer );
        const wxColour color = m_frame->GetColorSettings()->GetColor( aLayer ).WithAlpha( 1.0 ).ToColour();

        // The items are made with their swatch before they join the menu, which is the order a native menu wants it in.
        // A check item takes no picture on GTK, so Highlight is a plain item: choosing it on the highlighted layer again
        // takes the highlight off.
        wxMenuItem* hide = new wxMenuItem( &menu, ID_HIDE_THIS_LAYER, wxString::Format( _( "Hide %s" ), layerName ) );
        hide->SetBitmap( swatchBitmap( this, color ) );
        menu.Append( hide );

        wxMenuItem* highlight =
                new wxMenuItem( &menu, ID_HIGHLIGHT_THIS_LAYER, wxString::Format( _( "Highlight %s" ), layerName ) );
        highlight->SetBitmap( swatchBitmap( this, color ) );
        menu.Append( highlight );

        menu.AppendSeparator();
    }

    wxMenu* hideLayers = new wxMenu;
    int     index = 0;

    for( LAYER_TAB_SET set : AllLayerTabSets() )
        hideLayers->Append( ID_HIDE_SET_FIRST + index++, LayerTabSetLabel( set ) );

    menu.AppendSubMenu( hideLayers, _( "Hide Layers" ) );

    wxMenu* showLayers = new wxMenu;
    showLayers->Append( ID_SHOW_ALL_LAYERS, _( "All Layers" ) );
    showLayers->Append( ID_SHOW_ONLY_COPPER_LAYERS, _( "Only Copper Layers" ) );
    showLayers->AppendSeparator();
    index = 0;

    for( LAYER_TAB_SET set : AllLayerTabSets() )
        showLayers->Append( ID_SHOW_SET_FIRST + index++, LayerTabSetLabel( set ) );

    showLayers->AppendSeparator();

    wxMenu* presets = new wxMenu;
    appendPresets( presets );
    showLayers->AppendSubMenu( presets, _( "Layer Presets" ) );
    menu.AppendSubMenu( showLayers, _( "Show Layers" ) );
    menu.AppendSeparator();

    // Board Setup and the drill groups belong to the board editor
    menu.Append( ID_LAYER_STACK_MANAGER, _( "Layer Stack Manager..." ) )->Enable( isBoardEditor );
    menu.Append( ID_CONFIGURE_DRILL_SYMBOLS, _( "Configure Drill Symbols..." ) )->Enable( isBoardEditor );
    menu.AppendSeparator();

    menu.Append( ID_LAYER_DRAWING_ORDER, _( "Layer Drawing Order..." ) );

    wxMenu* tabOptions = new wxMenu;
    tabOptions->AppendCheckItem( ID_SHOW_TAB_BAR, _( "Show Layer Tab Bar" ) )->Check( true );
    tabOptions->AppendSeparator();
    tabOptions->AppendCheckItem( ID_ELECTRICAL_BOXES, _( "Color Boxes for Electrical Layers" ) )
            ->Check( !settings || settings->m_IsElectricalTabBoxShown );
    tabOptions->AppendCheckItem( ID_MECHANICAL_BOXES, _( "Color Boxes for Mechanical Layers" ) )
            ->Check( !settings || settings->m_IsMechanicalTabBoxShown );
    tabOptions->AppendCheckItem( ID_OTHER_BOXES, _( "Color Boxes for Other Layers" ) )
            ->Check( !settings || settings->m_IsOtherTabBoxShown );
    tabOptions->AppendSeparator();
    tabOptions->AppendCheckItem( ID_BOLD_CURRENT, _( "Draw Current Layer Name Bold" ) )->Check( isCurrentNameBold() );
    menu.AppendSubMenu( tabOptions, _( "Layer Tabs options" ) );
    menu.AppendSeparator();

    const LAYER_NAME_LENGTH length = LayerNameLengthFromSetting( settings ? settings->m_LayerTabNameLength : 2 );

    menu.AppendRadioItem( ID_NAMES_SHORT, _( "Use Short Layer Names" ) )->Check( length == LAYER_NAME_LENGTH::SHORT );
    menu.AppendRadioItem( ID_NAMES_MEDIUM, _( "Use Medium Layer Names" ) )
            ->Check( length == LAYER_NAME_LENGTH::MEDIUM );
    menu.AppendRadioItem( ID_NAMES_LONG, _( "Use Long Layer Names" ) )->Check( length == LAYER_NAME_LENGTH::LONG );
    menu.AppendCheckItem( ID_SHOW_LAYER_NUMBERS, _( "Show Layer Numbers" ) )
            ->Check( settings && settings->m_IsLayerTabNumberShown );
    menu.AppendSeparator();

    menu.AppendCheckItem( ID_FLIPPED, _( "Flipped" ) )->Check( m_frame->GetDisplayOptions().m_FlipBoardView );

    m_menuLayer = aLayer;
    PopupMenu( &menu );
}


void PCB_LAYER_TAB_BAR::onMenuCommand( wxCommandEvent& aEvent )
{
    BOARD* board = m_frame->GetBoard();

    if( !board )
        return;

    APPEARANCE_CONTROLS*       appearance = m_frame->GetAppearancePanel();
    PCB_VIEWERS_SETTINGS_BASE* settings = m_frame->GetViewerSettingsBase();
    const int                  id = aEvent.GetId();

    if( id >= ID_PRESET_FIRST && id <= ID_PRESET_LAST )
    {
        const size_t index = static_cast<size_t>( id - ID_PRESET_FIRST );

        if( index < m_menuPresetNames.size() )
            appearance->ApplyLayerPreset( m_menuPresetNames[index] );

        return;
    }

    switch( id )
    {
    case ID_HIGHLIGHT_THIS_LAYER:
    {
        // Highlighting is the high contrast display in its hidden mode with this layer made active: the layer keeps its
        // color and the others are not drawn, which separates it by luminance whatever its hue. The dimmed mode was
        // tried first and measured: it left the bottom copper layer's blue (the theme's darkest color) only 1.5 times as
        // bright as the dimmed top layer, where hidden gives 4 times. Choosing the entry again, on the layer already
        // highlighted, puts the display back to normal.
        PCB_DISPLAY_OPTIONS options = m_frame->GetDisplayOptions();

        if( m_menuLayer == m_frame->GetActiveLayer() && options.m_ContrastModeDisplay != HIGH_CONTRAST_MODE::NORMAL )
        {
            options.m_ContrastModeDisplay = HIGH_CONTRAST_MODE::NORMAL;
        }
        else
        {
            m_frame->SetActiveLayer( m_menuLayer );
            options.m_ContrastModeDisplay = HIGH_CONTRAST_MODE::HIDDEN;
        }

        m_frame->SetDisplayOptions( options );
        return;
    }

    case ID_LAYER_STACK_MANAGER:
        if( dynamic_cast<PCB_EDIT_FRAME*>( m_frame ) )
            m_frame->GetToolManager()->RunAction( PCB_ACTIONS::layerStackManager );

        return;

    case ID_CONFIGURE_DRILL_SYMBOLS: m_frame->GetToolManager()->RunAction( PCB_ACTIONS::showDrillGroups ); return;

    case ID_LAYER_DRAWING_ORDER: m_frame->ShowPreferences( _( "Display Options" ), _( "PCB Editor" ) ); return;

    case ID_SHOW_TAB_BAR: m_frame->ToggleLayerTabBar(); return;

    case ID_ELECTRICAL_BOXES:
    case ID_MECHANICAL_BOXES:
    case ID_OTHER_BOXES:
    case ID_BOLD_CURRENT:
        if( settings )
        {
            bool& option = id == ID_ELECTRICAL_BOXES   ? settings->m_IsElectricalTabBoxShown
                           : id == ID_MECHANICAL_BOXES ? settings->m_IsMechanicalTabBoxShown
                           : id == ID_OTHER_BOXES      ? settings->m_IsOtherTabBoxShown
                                                       : settings->m_IsCurrentTabNameBold;
            option = !option;
        }

        m_frame->RefreshLayerTabBar();
        return;

    case ID_NAMES_SHORT:
    case ID_NAMES_MEDIUM:
    case ID_NAMES_LONG:
        if( settings )
            settings->m_LayerTabNameLength = id == ID_NAMES_SHORT ? 0 : id == ID_NAMES_MEDIUM ? 1 : 2;

        m_frame->RefreshLayerTabBar();
        return;

    case ID_SHOW_LAYER_NUMBERS:
        if( settings )
            settings->m_IsLayerTabNumberShown = !settings->m_IsLayerTabNumberShown;

        m_frame->RefreshLayerTabBar();
        return;

    case ID_FLIPPED:
    {
        PCB_DISPLAY_OPTIONS options = m_frame->GetDisplayOptions();
        options.m_FlipBoardView = !options.m_FlipBoardView;
        m_frame->SetDisplayOptions( options );
        return;
    }

    default: break;
    }

    LAYER_TAB_COMMAND command = LAYER_TAB_COMMAND::SHOW_ALL_LAYERS;
    LAYER_TAB_SET     set = LAYER_TAB_SET::COPPER;

    if( id == ID_HIDE_THIS_LAYER )
    {
        command = LAYER_TAB_COMMAND::HIDE_THIS_LAYER;
    }
    else if( id == ID_SHOW_ONLY_COPPER_LAYERS )
    {
        command = LAYER_TAB_COMMAND::SHOW_ONLY_COPPER_LAYERS;
    }
    else if( id >= ID_HIDE_SET_FIRST && id <= ID_HIDE_SET_LAST )
    {
        command = LAYER_TAB_COMMAND::HIDE_SET;
        set = AllLayerTabSets()[static_cast<size_t>( id - ID_HIDE_SET_FIRST )];
    }
    else if( id >= ID_SHOW_SET_FIRST && id <= ID_SHOW_SET_LAST )
    {
        command = LAYER_TAB_COMMAND::SHOW_SET;
        set = AllLayerTabSets()[static_cast<size_t>( id - ID_SHOW_SET_FIRST )];
    }

    const LSET visible = appearance->GetVisibleLayerSet();
    const LSET enabled = board->GetEnabledLayers();
    const LSET newVisible = ApplyLayerTabCommand( command, m_menuLayer, visible, enabled, set );

    // The active layer must stay one that has a tab
    const PCB_LAYER_ID active = m_frame->GetActiveLayer();

    if( !newVisible.test( active ) )
    {
        PCB_LAYER_ID next = LayerToActivateAfterHiding( active, visible, enabled );

        if( command != LAYER_TAB_COMMAND::HIDE_THIS_LAYER )
        {
            const std::vector<PCB_LAYER_ID> order = LayerTabOrder( newVisible, enabled );
            next = order.empty() ? UNDEFINED_LAYER : order.front();
        }

        if( next != UNDEFINED_LAYER )
            m_frame->SetActiveLayer( next );
    }

    appearance->SetVisibleLayerSet( newVisible );
}

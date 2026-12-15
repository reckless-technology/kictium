/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2023 Ethan Chien <liangtie.qian@gmail.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <board.h>
#include <netinfo.h>
#include <vector>
#include <wx/string.h>
#include <settings/color_settings.h>
#include <wx/dcmemory.h>
#include <pcb_edit_frame.h>
#include <wx/variant.h>
#include "model_zones_overview.h"
#include <zone_pour_state.h>
#include <zone_manager/zone_pour_order.h>


wxDEFINE_EVENT( EVT_ZONES_OVERVIEW_COUNT_CHANGE, wxCommandEvent );


void MODEL_ZONES_OVERVIEW::SortFilteredZones()
{
    std::sort( m_filteredZones.begin(), m_filteredZones.end(),
               [&]( ZONE* const& l, ZONE* const& r )
               {
                   // Grouped by layer (a pour on several layers by its first), then by priority, as the order only means
                   // something between pours on the same layer
                   if( l->GetFirstLayer() != r->GetFirstLayer() )
                       return l->GetFirstLayer() < r->GetFirstLayer();

                   // Reordering only updates the bag, the clones keep their priority until apply
                   unsigned lPriority = m_zoneSettingsBag.GetZonePriority( l );
                   unsigned rPriority = m_zoneSettingsBag.GetZonePriority( r );

                   if( lPriority != rPriority )
                       return lPriority > rPriority;

                   return l->HigherPriority( r );
               } );
}


void MODEL_ZONES_OVERVIEW::OnRowCountChange()
{
    wxCommandEvent rowCountChange( EVT_ZONES_OVERVIEW_COUNT_CHANGE );
    rowCountChange.SetInt( GetCount() );
    wxPostEvent( m_parent, rowCountChange );
}


static wxBitmap MakeBitmapForLayers( LSEQ const& layers, COLOR_SETTINGS const& settings, const wxSize& aSize )
{
    wxBitmap   bitmap( aSize );
    wxBrush    brush;
    wxPen      pen;
    wxMemoryDC iconDC;

    iconDC.SelectObject( bitmap );
    brush.SetStyle( wxBRUSHSTYLE_SOLID );
    const int                 layer_cout = layers.size();
    std::vector<PCB_LAYER_ID> layersToDraw;

    if( layer_cout > 4 )
    {
        for( const PCB_LAYER_ID& i : { layers[0], layers[1], layers[layer_cout - 1], layers[layer_cout - 2] } )
            layersToDraw.push_back( i );
    }
    else
    {
        layersToDraw = layers;
    }

    const int step = static_cast<int>( aSize.y / layersToDraw.size() );

    for( size_t i = 0; i < layersToDraw.size(); ++i )
    {
        const KIGFX::COLOR4D color = settings.GetColor( layersToDraw[i] );
        brush.SetColour( color.ToColour() );
        pen.SetColour( color.ToColour() );
        iconDC.SetBrush( brush );
        iconDC.SetPen( pen );
        iconDC.DrawRectangle( 0, i * step, aSize.x, step );
    }

    return bitmap;
}


MODEL_ZONES_OVERVIEW::MODEL_ZONES_OVERVIEW( wxWindow* aParent, PCB_BASE_FRAME* aFrame,
                                            ZONE_SETTINGS_BAG& aZoneSettingsBag ) :
        m_parent( aParent ),
        m_frame( aFrame ),
        m_zoneSettingsBag( aZoneSettingsBag ),
        m_sortByName( true ),
        m_sortByNet( true ),
        m_layerFilter( UNDEFINED_LAYER )
{
    m_filteredZones = m_zoneSettingsBag.GetClonedZoneList();
    SortFilteredZones();
    Reset( m_filteredZones.size() );
}


void MODEL_ZONES_OVERVIEW::GetValueByRow( wxVariant& aVariant, unsigned aRow, unsigned aCol ) const
{
    if( static_cast<size_t>( aRow ) + 1 > m_filteredZones.size() )
        return;

    const ZONE& cur = *m_filteredZones[aRow];

    switch( aCol )
    {
    case NAME: aVariant = cur.GetZoneName(); break;

    case NET: aVariant = cur.GetNet()->GetNetname(); break;

    case LAYERS:
    {
        wxArrayString layers;

        for( PCB_LAYER_ID layer : cur.GetLayerSet().Seq() )
            layers.Add( m_frame->GetBoard()->GetLayerName( layer ) );

        aVariant << wxDataViewIconText( wxJoin( layers, ',' ),
                                        MakeBitmapForLayers( cur.GetLayerSet().UIOrder(), *m_frame->GetColorSettings(),
                                                             wxSize( LAYER_BAR_WIDTH, LAYER_BAR_HEIGHT ) ) );
        break;
    }

    case AREA:
        aVariant = m_frame->MessageTextFromValue( const_cast<ZONE&>( cur ).CalculateOutlineArea(), true,
                                                  EDA_DATA_TYPE::AREA );
        break;

    case SHELVED: aVariant = cur.IsShelved(); break;

    case MODIFIED: aVariant = POLYGON_POURS::IsModified( cur ); break;

    case LOCKED: aVariant = cur.IsLocked(); break;

    case IGNORE_ONLINE_DRC: aVariant = cur.IsIgnoringOnlineDrc(); break;

    case POUR_CLASS: aVariant = cur.GetPourClass(); break;

    default: break;
    }
}


void MODEL_ZONES_OVERVIEW::EnableFilterByName( bool aEnable )
{
    m_sortByName = aEnable;
}


void MODEL_ZONES_OVERVIEW::EnableFilterByNet( bool aEnable )
{
    m_sortByNet = aEnable;
}


void MODEL_ZONES_OVERVIEW::SetLayerFilter( PCB_LAYER_ID aLayer )
{
    m_layerFilter = aLayer;
}


bool MODEL_ZONES_OVERVIEW::SetValueByRow( const wxVariant& aVariant, unsigned aRow, unsigned aCol )
{
    using POLYGON_POURS::POUR_CHANGE;

    if( static_cast<size_t>( aRow ) + 1 > m_filteredZones.size() || !m_onCheck || aVariant.GetType() != wxS( "bool" ) )
        return false;

    const bool isTicked = aVariant.GetBool();

    switch( aCol )
    {
    case SHELVED: m_onCheck( m_filteredZones[aRow], isTicked ? POUR_CHANGE::SHELVE : POUR_CHANGE::UNSHELVE ); break;

    case LOCKED: m_onCheck( m_filteredZones[aRow], isTicked ? POUR_CHANGE::LOCK : POUR_CHANGE::UNLOCK ); break;

    case IGNORE_ONLINE_DRC:
        m_onCheck( m_filteredZones[aRow], isTicked ? POUR_CHANGE::IGNORE_VIOLATIONS : POUR_CHANGE::KEEP_VIOLATIONS );
        break;

    default: return false;
    }

    return true;
}


unsigned int MODEL_ZONES_OVERVIEW::GetCount() const
{
    return m_filteredZones.size();
}


ZONE* MODEL_ZONES_OVERVIEW::GetZone( wxDataViewItem const& aItem ) const
{
    if( !aItem.IsOk() )
        return nullptr;

    unsigned int aRow = GetRow( aItem );

    if( aRow + 1 > GetCount() )
        return nullptr;

    return m_filteredZones[aRow];
}


wxDataViewItem MODEL_ZONES_OVERVIEW::GetItemByZone( ZONE* aZone ) const
{
    if( !aZone )
        return {};

    for( size_t i = 0; i < m_filteredZones.size(); i++ )
    {
        if( m_filteredZones[i] == aZone )
            return GetItem( i );
    }

    return {};
}


std::optional<unsigned> MODEL_ZONES_OVERVIEW::MoveZoneIndex( unsigned aIndex, ZONE_INDEX_MOVEMENT aMovement )
{
    using POLYGON_POURS::POUR_MOVE;

    POUR_MOVE move = POUR_MOVE::UP;

    switch( aMovement )
    {
    case ZONE_INDEX_MOVEMENT::MOVE_UP: move = POUR_MOVE::UP; break;
    case ZONE_INDEX_MOVEMENT::MOVE_DOWN: move = POUR_MOVE::DOWN; break;
    case ZONE_INDEX_MOVEMENT::MOVE_TO_TOP: move = POUR_MOVE::TO_TOP; break;
    case ZONE_INDEX_MOVEMENT::MOVE_TO_BOTTOM: move = POUR_MOVE::TO_BOTTOM; break;
    }

    // Only pours that share a layer trade priorities: the order between pours on other layers means nothing
    const std::vector<ZONE*> before = m_filteredZones;

    std::optional<unsigned> index =
            POLYGON_POURS::MovePourInLayer( m_filteredZones, aIndex, move,
                                            [&]( ZONE* aFirst, ZONE* aSecond )
                                            {
                                                m_zoneSettingsBag.SwapPriority( aFirst, aSecond );
                                            } );

    for( unsigned row = 0; row < m_filteredZones.size(); ++row )
    {
        if( m_filteredZones[row] != before[row] )
            RowChanged( row );
    }

    return index;
}


std::optional<unsigned> MODEL_ZONES_OVERVIEW::SwapZonePriority( unsigned aDragIndex, unsigned aDropIndex )
{
    for( const unsigned i : { aDragIndex, aDropIndex } )
    {
        if( !( i < GetCount() ) )
            return {};
    }

    if( aDragIndex == aDropIndex )
        return aDragIndex;

    // The order between pours on different layers means nothing, so they do not trade
    if( !POLYGON_POURS::SharesCopperLayer( *m_filteredZones[aDragIndex], *m_filteredZones[aDropIndex] ) )
        return {};

    m_zoneSettingsBag.SwapPriority( m_filteredZones[aDragIndex], m_filteredZones[aDropIndex] );
    std::swap( m_filteredZones[aDragIndex], m_filteredZones[aDropIndex] );

    for( const unsigned int row : { aDragIndex, aDropIndex } )
        RowChanged( row );

    return aDropIndex;
}


wxDataViewItem MODEL_ZONES_OVERVIEW::ApplyFilter( wxString const& aFilterText, wxDataViewItem aSelection )
{
    if( m_zoneSettingsBag.GetClonedZoneList().empty() )
        return {};

    wxString lowerFilterText = aFilterText.Strip( wxString::both ).Lower();

    if( lowerFilterText.empty() )
        return ClearFilter( aSelection );

    ZONE* selected_zone = GetZone( aSelection );
    m_filteredZones.clear();

    for( ZONE* zone : m_zoneSettingsBag.GetClonedZoneList() )
    {
        if( m_layerFilter != UNDEFINED_LAYER && !zone->GetLayerSet().Contains( m_layerFilter ) )
            continue;

        if( ( m_sortByName && zone->GetZoneName().Lower().Contains( lowerFilterText ) )
            || ( m_sortByNet && zone->GetNetname().Lower().Contains( lowerFilterText ) ) )
        {
            m_filteredZones.push_back( zone );
        }
    }

    SortFilteredZones();
    Reset( GetCount() );
    OnRowCountChange();
    return GetItemByZone( selected_zone );
}


wxDataViewItem MODEL_ZONES_OVERVIEW::ClearFilter( wxDataViewItem aSelection )
{
    if( m_zoneSettingsBag.GetClonedZoneList().empty() )
        return {};

    ZONE* zone = GetZone( aSelection );
    m_filteredZones.clear();

    for( ZONE* z : m_zoneSettingsBag.GetClonedZoneList() )
    {
        if( m_layerFilter == UNDEFINED_LAYER || z->GetLayerSet().Contains( m_layerFilter ) )
            m_filteredZones.push_back( z );
    }

    SortFilteredZones();
    Reset( GetCount() );
    OnRowCountChange();
    return GetItemByZone( zone );
}

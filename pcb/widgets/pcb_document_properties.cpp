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

#include "pcb_document_properties.h"

#include <vector>

#include <board.h>
#include <footprint.h>
#include <i18n_utility.h>
#include <layer_ids.h>
#include <page_info.h>
#include <project/board_project_settings.h>
#include <dialogs/panel_snapping.h>
#include <widgets/document_property_rows.h>
#include <settings/snap_settings.h>


namespace
{
using namespace PCB_DOCUMENT_KEYS;

const wxString& snapGroup = DOCUMENT_ROW_GROUPS::SNAP;
const wxString  infoGroup = _HKI( "Board Information" );
const wxString& gridGroup = DOCUMENT_ROW_GROUPS::GRID;
const wxString  otherGroup = _HKI( "Other" );

/// The unit choices, in the order the Units row lists them.
const EDA_UNITS unitChoices[] = { EDA_UNITS::MM, EDA_UNITS::MILS, EDA_UNITS::INCH };


int unitIndex( EDA_UNITS aUnits )
{
    for( int ii = 0; ii < 3; ++ii )
    {
        if( unitChoices[ii] == aUnits )
            return ii;
    }

    return 0;
}
} // namespace


DOCUMENT_PROPERTIES BuildPcbDocumentProperties( const PCB_DOCUMENT_STORES& aStores )
{
    using ROW = DOCUMENT_PROPERTY;

    DOCUMENT_PROPERTIES rows;

    PCB_SELECTION_FILTER_OPTIONS* filter = aStores.filter;
    MAGNETIC_SETTINGS*            magnetic = aStores.magnetic;
    SNAP_INFERENCE_SETTINGS*      inference = aStores.inference;
    PCB_DOCUMENT_STORES           stores = aStores; // the closures outlive the caller's struct

    if( filter )
    {
        const std::vector<SELECTION_FILTER_KIND<PCB_SELECTION_FILTER_OPTIONS>> filterKinds = {
            { FILTER_LOCKED, _( "Locked items" ), &PCB_SELECTION_FILTER_OPTIONS::lockedItems },
            { FILTER_FOOTPRINTS, _( "Footprints" ), &PCB_SELECTION_FILTER_OPTIONS::footprints },
            { FILTER_TEXT, _( "Text" ), &PCB_SELECTION_FILTER_OPTIONS::text },
            { FILTER_TRACKS, _( "Tracks" ), &PCB_SELECTION_FILTER_OPTIONS::tracks },
            { FILTER_VIAS, _( "Vias" ), &PCB_SELECTION_FILTER_OPTIONS::vias },
            { FILTER_PADS, _( "Pads" ), &PCB_SELECTION_FILTER_OPTIONS::pads },
            { FILTER_GRAPHICS, _( "Graphics" ), &PCB_SELECTION_FILTER_OPTIONS::graphics },
            { FILTER_ZONES, _( "Zones" ), &PCB_SELECTION_FILTER_OPTIONS::zones },
            { FILTER_KEEPOUTS, _( "Rule Areas" ), &PCB_SELECTION_FILTER_OPTIONS::keepouts },
            { FILTER_DIMENSIONS, _( "Dimensions" ), &PCB_SELECTION_FILTER_OPTIONS::dimensions },
            { FILTER_POINTS, _( "Points" ), &PCB_SELECTION_FILTER_OPTIONS::points },
            { FILTER_GRID_ITEMS, _( "Grid Items" ), &PCB_SELECTION_FILTER_OPTIONS::gridItems },
            { FILTER_OTHER, _( "Other items" ), &PCB_SELECTION_FILTER_OPTIONS::otherItems },
        };

        // The Selection Filter pane shows the same options, so every edit tells it to redraw its check boxes
        AddSelectionFilterRows( rows, filter, filterKinds, stores.filterChanged );
    }

    if( aStores.gridSnapping )
        AddSnapToGridRow( rows, aStores.gridSnapping );

    if( magnetic )
    {
        wxArrayString layerChoices;
        layerChoices.Add( _( "Current layer" ) );
        layerChoices.Add( _( "All layers" ) );

        rows.push_back( ROW::Choice(
                snapGroup, SNAP_LAYERS, _( "Snapping" ), layerChoices,
                [magnetic]()
                {
                    return magnetic->allLayers ? 1 : 0;
                },
                [magnetic]( int aIndex )
                {
                    magnetic->allLayers = aIndex == 1;
                } ) );

        std::vector<MAGNETIC_OPTIONS> routingOptions = MagneticSnapOptions( true );
        std::vector<MAGNETIC_OPTIONS> plainOptions = MagneticSnapOptions( false );

        wxArrayString routingLabels;
        wxArrayString plainLabels;

        for( MAGNETIC_OPTIONS option : routingOptions )
            routingLabels.Add( MagneticSnapLabel( option ) );

        for( MAGNETIC_OPTIONS option : plainOptions )
            plainLabels.Add( MagneticSnapLabel( option ) );

        rows.push_back( ROW::Choice(
                snapGroup, SNAP_PADS, _( "Snap to pads" ), routingLabels,
                [magnetic, routingOptions]()
                {
                    return MagneticSnapIndex( routingOptions, magnetic->pads );
                },
                [magnetic, routingOptions]( int aIndex )
                {
                    magnetic->pads = MagneticSnapValue( routingOptions, aIndex );
                } ) );

        rows.push_back( ROW::Choice(
                snapGroup, SNAP_TRACKS, _( "Snap to tracks and vias" ), routingLabels,
                [magnetic, routingOptions]()
                {
                    return MagneticSnapIndex( routingOptions, magnetic->tracks );
                },
                [magnetic, routingOptions]( int aIndex )
                {
                    magnetic->tracks = MagneticSnapValue( routingOptions, aIndex );
                } ) );

        rows.push_back( ROW::Choice(
                snapGroup, SNAP_GRAPHICS, _( "Snap to graphics" ), plainLabels,
                [magnetic, plainOptions]()
                {
                    return MagneticSnapIndex( plainOptions, magnetic->graphics ? MAGNETIC_OPTIONS::CAPTURE_ALWAYS
                                                                               : MAGNETIC_OPTIONS::NO_EFFECT );
                },
                [magnetic, plainOptions]( int aIndex )
                {
                    magnetic->graphics = MagneticSnapValue( plainOptions, aIndex ) == MAGNETIC_OPTIONS::CAPTURE_ALWAYS;
                } ) );
    }

    if( inference )
        AddSnapInferenceRows( rows, inference );

    if( BOARD* board = aStores.board )
    {
        // A light, read-only summary.  The full report is the Board Information report's job.
        auto length = [stores]( long long aValue )
        {
            return stores.formatLength ? stores.formatLength( aValue ) : wxString::Format( wxS( "%lld" ), aValue );
        };

        rows.push_back( ROW::Info( infoGroup, INFO_WIDTH, _( "Board width" ),
                                   [board, length]()
                                   {
                                       return length( board->GetBoardEdgesBoundingBox().GetWidth() );
                                   } ) );
        rows.push_back( ROW::Info( infoGroup, INFO_HEIGHT, _( "Board height" ),
                                   [board, length]()
                                   {
                                       return length( board->GetBoardEdgesBoundingBox().GetHeight() );
                                   } ) );
        rows.push_back( ROW::Info( infoGroup, INFO_COMPONENTS, _( "Components" ),
                                   [board]()
                                   {
                                       return wxString::Format( wxS( "%d" ), (int) board->Footprints().size() );
                                   } ) );
        rows.push_back( ROW::Info( infoGroup, INFO_TOP, _( "Top" ),
                                   [board]()
                                   {
                                       int count = 0;

                                       for( const FOOTPRINT* footprint : board->Footprints() )
                                           count += footprint->GetLayer() == F_Cu ? 1 : 0;

                                       return wxString::Format( wxS( "%d" ), count );
                                   } ) );
        rows.push_back( ROW::Info( infoGroup, INFO_BOTTOM, _( "Bottom" ),
                                   [board]()
                                   {
                                       int count = 0;

                                       for( const FOOTPRINT* footprint : board->Footprints() )
                                           count += footprint->GetLayer() == B_Cu ? 1 : 0;

                                       return wxString::Format( wxS( "%d" ), count );
                                   } ) );
        rows.push_back( ROW::Info( infoGroup, INFO_LAYERS, _( "Copper layers" ),
                                   [board]()
                                   {
                                       return wxString::Format( wxS( "%d" ), board->GetCopperLayerCount() );
                                   } ) );
        rows.push_back( ROW::Info( infoGroup, INFO_NETS, _( "Nets" ),
                                   [board]()
                                   {
                                       // Net 0 is the unconnected net
                                       unsigned count = board->GetNetCount();
                                       return wxString::Format( wxS( "%u" ), count > 0 ? count - 1 : 0 );
                                   } ) );
    }

    AddGridRows( rows, stores.gridNames, stores.getGridIndex, stores.selectGrid, stores.getGridVisible,
                 stores.setGridVisible );

    if( stores.getGridOrigin && stores.setGridOrigin )
    {
        rows.push_back( ROW::Length(
                gridGroup, GRID_ORIGIN_X, _( "Grid origin X" ),
                [stores]()
                {
                    return stores.getGridOrigin( true );
                },
                [stores]( long long aValue )
                {
                    stores.setGridOrigin( true, aValue );
                } ) );
        rows.push_back( ROW::Length(
                gridGroup, GRID_ORIGIN_Y, _( "Grid origin Y" ),
                [stores]()
                {
                    return stores.getGridOrigin( false );
                },
                [stores]( long long aValue )
                {
                    stores.setGridOrigin( false, aValue );
                } ) );
    }

    if( stores.getUnits && stores.setUnits )
    {
        wxArrayString unitLabels;
        unitLabels.Add( _( "Millimeters" ) );
        unitLabels.Add( _( "Mils" ) );
        unitLabels.Add( _( "Inches" ) );

        rows.push_back( ROW::Choice(
                otherGroup, UNITS, _( "Units" ), unitLabels,
                [stores]()
                {
                    return unitIndex( stores.getUnits() );
                },
                [stores]( int aIndex )
                {
                    if( aIndex >= 0 && aIndex < 3 )
                        stores.setUnits( unitChoices[aIndex] );
                } ) );
    }

    if( BOARD* board = aStores.board )
    {
        auto length = [stores]( long long aValue )
        {
            return stores.formatLength ? stores.formatLength( aValue ) : wxString::Format( wxS( "%lld" ), aValue );
        };

        // Altium greys the sheet's origin and size out too: the page is changed in Page Settings
        rows.push_back( ROW::Info( otherGroup, PAGE_SIZE, _( "Sheet size" ),
                                   [board]()
                                   {
                                       return board->GetPageSettings().GetTypeAsString();
                                   } ) );
        rows.push_back( ROW::Info( otherGroup, PAGE_WIDTH, _( "Sheet width" ),
                                   [board, length]()
                                   {
                                       return length( pcbIUScale.MilsToIU( board->GetPageSettings().GetWidthMils() ) );
                                   } ) );
        rows.push_back( ROW::Info( otherGroup, PAGE_HEIGHT, _( "Sheet height" ),
                                   [board, length]()
                                   {
                                       return length( pcbIUScale.MilsToIU( board->GetPageSettings().GetHeightMils() ) );
                                   } ) );
    }

    return rows;
}

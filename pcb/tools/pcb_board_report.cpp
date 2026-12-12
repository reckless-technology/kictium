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

#include "pcb_board_report.h"

#include <algorithm>
#include <climits>
#include <memory>
#include <map>
#include <optional>
#include <set>
#include <tuple>

#include <wx/intl.h>

#include <board.h>
#include <netinfo.h>
#include <board_design_settings.h>
#include <board_stackup_manager/board_stackup.h>
#include <footprint.h>
#include <geometry/shape.h>
#include <geometry/shape_poly_set.h>
#include <layer_ids.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <widgets/report_severity.h>
#include <zone.h>

#include "pcb_measure_model.h"
#include "pcb_netlist_status.h"
#include <drc/drc_item.h>


const std::vector<BOARD_REPORT_ITEM>& AllBoardReportItems()
{
    static const std::vector<BOARD_REPORT_ITEM> items = { BOARD_REPORT_ITEM::BOARD_SPECIFICATIONS,
                                                          BOARD_REPORT_ITEM::LAYER_INFORMATION,
                                                          BOARD_REPORT_ITEM::LAYER_PAIRS,
                                                          BOARD_REPORT_ITEM::COPPER_AREA,
                                                          BOARD_REPORT_ITEM::HOLE_AND_SLOT_SIZES,
                                                          BOARD_REPORT_ITEM::ANNULAR_RINGS,
                                                          BOARD_REPORT_ITEM::MASK_AND_PASTE_EXPANSIONS,
                                                          BOARD_REPORT_ITEM::RULE_VIOLATIONS,
                                                          BOARD_REPORT_ITEM::NET_LENGTHS,
                                                          BOARD_REPORT_ITEM::HOLE_TO_HOLE_DISTANCES,
                                                          BOARD_REPORT_ITEM::STACKUP_THICKNESSES };

    return items;
}


wxString BoardReportItemName( BOARD_REPORT_ITEM aItem )
{
    switch( aItem )
    {
    case BOARD_REPORT_ITEM::BOARD_SPECIFICATIONS: return _( "Board Specifications" );
    case BOARD_REPORT_ITEM::LAYER_INFORMATION: return _( "Layer Information" );
    case BOARD_REPORT_ITEM::LAYER_PAIRS: return _( "Layer Pair" );
    case BOARD_REPORT_ITEM::COPPER_AREA: return _( "Copper Area" );
    case BOARD_REPORT_ITEM::HOLE_AND_SLOT_SIZES: return _( "Hole and Slot Sizes" );
    case BOARD_REPORT_ITEM::ANNULAR_RINGS: return _( "Annular Rings" );
    case BOARD_REPORT_ITEM::MASK_AND_PASTE_EXPANSIONS: return _( "Pad Mask and Paste Expansions" );
    case BOARD_REPORT_ITEM::RULE_VIOLATIONS: return _( "Rule Violations" );
    case BOARD_REPORT_ITEM::NET_LENGTHS: return _( "Net Lengths" );
    case BOARD_REPORT_ITEM::HOLE_TO_HOLE_DISTANCES: return _( "Hole to Hole Distances" );
    case BOARD_REPORT_ITEM::STACKUP_THICKNESSES: return _( "Stackup Thicknesses" );
    }

    return wxEmptyString;
}


namespace
{
/// A drilled hole as the spacing sweep sees it
struct HOLE
{
    std::shared_ptr<SHAPE> shape;
    BOX2I                  box;
    wxString               name;
    bool                   isIncluded = true;
};


wxString holeName( const PAD& aPad )
{
    const FOOTPRINT* footprint = aPad.GetParentFootprint();

    return wxString::Format( _( "pad %s-%s" ), footprint ? footprint->GetReference() : wxString( wxS( "?" ) ),
                             aPad.GetNumber() );
}
} // namespace


HOLE_SPACING FindSmallestHoleSpacing( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions )
{
    std::vector<HOLE> holes;

    auto isIncluded = [&]( const BOARD_ITEM* aItem )
    {
        if( !aOptions.isSelectedOnly || aOptions.selection.count( aItem ) )
            return true;

        const BOARD_ITEM* parent = aItem->GetParentFootprint();

        return parent && aOptions.selection.count( parent );
    };

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( const PAD* pad : footprint->Pads() )
        {
            if( !pad->HasHole() )
                continue;

            std::shared_ptr<SHAPE> shape = pad->GetEffectiveHoleShape();

            holes.push_back( { shape, shape->BBox(), holeName( *pad ), isIncluded( pad ) } );
        }
    }

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        if( track->Type() != PCB_VIA_T )
            continue;

        const PCB_VIA*         via = static_cast<const PCB_VIA*>( track );
        std::shared_ptr<SHAPE> shape = via->GetEffectiveHoleShape();

        holes.push_back( { shape, shape->BBox(),
                           wxString::Format( _( "via at (%smm, %smm)" ),
                                             wxString::FromCDouble( via->GetPosition().x / pcbIUScale.IU_PER_MM, 3 ),
                                             wxString::FromCDouble( via->GetPosition().y / pcbIUScale.IU_PER_MM, 3 ) ),
                           isIncluded( via ) } );
    }

    HOLE_SPACING result;
    result.holeCount = static_cast<int>( holes.size() );

    std::sort( holes.begin(), holes.end(),
               []( const HOLE& aFirst, const HOLE& aSecond )
               {
                   return aFirst.box.GetLeft() < aSecond.box.GetLeft();
               } );

    int best = INT_MAX / 2;

    for( size_t first = 0; first < holes.size(); ++first )
    {
        for( size_t second = first + 1; second < holes.size(); ++second )
        {
            // Sorted by left edge: nothing further along can be nearer than this
            if( holes[second].box.GetLeft() >= holes[first].box.GetRight() + best )
                break;

            if( !holes[first].isIncluded && !holes[second].isIncluded )
                continue;

            int actual = 0;

            if( holes[first].shape->Collide( holes[second].shape.get(), best, &actual ) )
            {
                best = actual;
                result.isFound = true;
                result.distance = actual;
                result.first = holes[first].name;
                result.second = holes[second].name;
            }
        }
    }

    return result;
}


namespace
{
/// The items the report is about: the whole board's, or the selection's
struct REPORT_ITEMS
{
    std::vector<const FOOTPRINT*> footprints;
    std::vector<const PAD*>       pads;
    std::vector<const PCB_VIA*>   vias;
    std::vector<const PCB_TRACK*> tracks; ///< straight and arc tracks, vias not included
    std::vector<const ZONE*>      zones;
};


REPORT_ITEMS gatherItems( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions )
{
    REPORT_ITEMS items;

    auto isIncluded = [&]( const BOARD_ITEM* aItem )
    {
        if( !aOptions.isSelectedOnly )
            return true;

        if( aOptions.selection.count( aItem ) )
            return true;

        const BOARD_ITEM* parent = aItem->GetParentFootprint();

        return parent && aOptions.selection.count( parent );
    };

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( isIncluded( footprint ) )
            items.footprints.push_back( footprint );

        for( const PAD* pad : footprint->Pads() )
        {
            if( isIncluded( pad ) )
                items.pads.push_back( pad );
        }
    }

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        if( !isIncluded( track ) )
            continue;

        if( track->Type() == PCB_VIA_T )
            items.vias.push_back( static_cast<const PCB_VIA*>( track ) );
        else
            items.tracks.push_back( track );
    }

    for( const ZONE* zone : aBoard.Zones() )
    {
        if( isIncluded( zone ) )
            items.zones.push_back( zone );
    }

    return items;
}


wxString length( double aValue, EDA_UNITS aUnits )
{
    return FormatMeasureValue( aValue, aUnits );
}


wxString squareMillimeters( double aSquareIu )
{
    return wxString::FromCDouble( aSquareIu / ( pcbIUScale.IU_PER_MM * pcbIUScale.IU_PER_MM ), 3 ) + wxS( " mm2" );
}


void addSection( wxString& aReport, BOARD_REPORT_ITEM aItem, const std::vector<wxString>& aLines )
{
    if( !aReport.IsEmpty() )
        aReport += wxS( "\n" );

    aReport += BoardReportItemName( aItem ) + wxS( "\n" )
               + wxString( wxS( '-' ), BoardReportItemName( aItem ).length() ) + wxS( "\n" );

    for( const wxString& line : aLines )
        aReport += line + wxS( "\n" );
}


std::vector<wxString> specifications( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                      const REPORT_ITEMS& aItems )
{
    std::vector<wxString> lines;

    BOX2I box;
    bool  isBoxStarted = false;

    auto extend = [&]( const BOX2I& aBox )
    {
        if( isBoxStarted )
            box.Merge( aBox );
        else
            box = aBox;

        isBoxStarted = true;
    };

    if( aOptions.isSelectedOnly )
    {
        for( const BOARD_ITEM* item : aOptions.selection )
            extend( item->GetBoundingBox() );
    }
    else
    {
        extend( aBoard.GetBoardEdgesBoundingBox() );
    }

    if( isBoxStarted )
    {
        lines.push_back( wxString::Format( _( "Size: %s x %s" ), length( box.GetWidth(), aOptions.units ),
                                           length( box.GetHeight(), aOptions.units ) ) );
    }

    if( !aOptions.isSelectedOnly )
    {
        lines.push_back( wxString::Format( _( "Thickness: %s" ),
                                           length( aBoard.GetDesignSettings().GetBoardThickness(), aOptions.units ) ) );
        lines.push_back( wxString::Format( _( "Copper layers: %d" ), aBoard.GetCopperLayerCount() ) );
        // The board's list holds the no-net entry (net 0), which is no net; the other reports count named nets (#472)
        int netCount = 0;

        for( const NETINFO_ITEM* net : aBoard.GetNetInfo() )
        {
            if( net->GetNetCode() > 0 )
                ++netCount;
        }

        lines.push_back( wxString::Format( _( "Nets: %d" ), netCount ) );
    }

    int topComponents = 0;

    for( const FOOTPRINT* footprint : aItems.footprints )
        topComponents += footprint->GetLayer() == F_Cu ? 1 : 0;

    lines.push_back( wxString::Format( _( "Components: %d (%d top, %d bottom)" ),
                                       static_cast<int>( aItems.footprints.size() ), topComponents,
                                       static_cast<int>( aItems.footprints.size() ) - topComponents ) );
    lines.push_back( wxString::Format( _( "Pads: %d" ), static_cast<int>( aItems.pads.size() ) ) );
    lines.push_back( wxString::Format( _( "Vias: %d" ), static_cast<int>( aItems.vias.size() ) ) );
    lines.push_back( wxString::Format( _( "Tracks: %d" ), static_cast<int>( aItems.tracks.size() ) ) );
    lines.push_back( wxString::Format( _( "Zones: %d" ), static_cast<int>( aItems.zones.size() ) ) );

    return lines;
}


std::vector<wxString> layerInformation( const BOARD& aBoard )
{
    std::vector<wxString> lines;

    for( PCB_LAYER_ID layer : aBoard.GetEnabledLayers().UIOrder() )
    {
        lines.push_back( wxString::Format( wxS( "%s (%s)" ), aBoard.GetLayerName( layer ),
                                           IsCopperLayer( layer ) ? _( "copper" ) : _( "technical" ) ) );
    }

    return lines;
}


std::vector<wxString> layerPairs( const BOARD& aBoard, const REPORT_ITEMS& aItems )
{
    std::map<std::pair<int, int>, int> spans;

    for( const PCB_VIA* via : aItems.vias )
        spans[{ static_cast<int>( via->TopLayer() ), static_cast<int>( via->BottomLayer() ) }]++;

    std::vector<wxString> lines;

    for( const auto& [span, count] : spans )
    {
        lines.push_back( wxString::Format( _( "%s - %s: %d vias" ),
                                           aBoard.GetLayerName( static_cast<PCB_LAYER_ID>( span.first ) ),
                                           aBoard.GetLayerName( static_cast<PCB_LAYER_ID>( span.second ) ), count ) );
    }

    if( lines.empty() )
        lines.push_back( _( "No vias" ) );

    return lines;
}


std::vector<wxString> copperArea( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                  const REPORT_ITEMS& aItems )
{
    std::vector<wxString> lines;

    double outlineArea = 0.0;

    if( !aOptions.isSelectedOnly )
    {
        SHAPE_POLY_SET outline;

        if( const_cast<BOARD&>( aBoard ).GetBoardPolygonOutlines( outline, false ) )
            outlineArea = outline.Area();
    }

    constexpr int maximumError = 5000; // nm

    for( PCB_LAYER_ID layer : aBoard.GetEnabledLayers().CuStack() )
    {
        SHAPE_POLY_SET copper;

        for( const PAD* pad : aItems.pads )
        {
            if( pad->IsOnLayer( layer ) )
                pad->TransformShapeToPolygon( copper, layer, 0, maximumError, ERROR_INSIDE );
        }

        for( const PCB_VIA* via : aItems.vias )
        {
            if( via->IsOnLayer( layer ) )
                via->TransformShapeToPolygon( copper, layer, 0, maximumError, ERROR_INSIDE );
        }

        for( const PCB_TRACK* track : aItems.tracks )
        {
            if( track->IsOnLayer( layer ) )
                track->TransformShapeToPolygon( copper, layer, 0, maximumError, ERROR_INSIDE );
        }

        for( const ZONE* zone : aItems.zones )
        {
            if( zone->IsOnLayer( layer ) && zone->IsFilled() && !zone->GetIsRuleArea() )
                copper.Append( *zone->GetFilledPolysList( layer ) );
        }

        copper.Simplify();

        wxString line =
                wxString::Format( wxS( "%s: %s" ), aBoard.GetLayerName( layer ), squareMillimeters( copper.Area() ) );

        if( outlineArea > 0.0 )
            line += wxString::Format( wxS( " (%s%%)" ),
                                      wxString::FromCDouble( 100.0 * copper.Area() / outlineArea, 1 ) );

        lines.push_back( line );
    }

    return lines;
}


std::vector<wxString> holeSizes( const BOARD_REPORT_OPTIONS& aOptions, const REPORT_ITEMS& aItems )
{
    // kind, shape, width, height, in the order a person reads them
    std::map<std::tuple<wxString, wxString, int, int>, int> holes;

    for( const PAD* pad : aItems.pads )
    {
        if( !pad->HasHole() )
            continue;

        const VECTOR2I drill = pad->GetDrillSize();
        const bool     isSlot = drill.x != drill.y;
        const wxString kind = pad->GetAttribute() == PAD_ATTRIB::NPTH ? _( "Non-plated pad" ) : _( "Plated pad" );

        holes[{ kind, isSlot ? _( "slot" ) : _( "round" ), drill.x, drill.y }]++;
    }

    for( const PCB_VIA* via : aItems.vias )
        holes[{ _( "Via" ), _( "round" ), via->GetDrillValue(), via->GetDrillValue() }]++;

    std::vector<wxString> lines;

    for( const auto& [description, count] : holes )
    {
        const auto& [kind, shape, width, height] = description;

        wxString size = length( width, aOptions.units );

        if( width != height )
            size += wxS( " x " ) + length( height, aOptions.units );

        lines.push_back( wxString::Format( _( "%s, %s, %s: %d" ), kind, shape, size, count ) );
    }

    if( lines.empty() )
        lines.push_back( _( "No holes" ) );

    return lines;
}


std::vector<wxString> annularRings( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                    const REPORT_ITEMS& aItems )
{
    std::vector<wxString> lines;

    auto summarize = [&]( const wxString& aKind, const std::vector<int>& aRings, std::optional<int> aMinimumAllowed )
    {
        if( aRings.empty() )
            return;

        const int smallest = *std::min_element( aRings.begin(), aRings.end() );
        const int largest = *std::max_element( aRings.begin(), aRings.end() );

        wxString line =
                wxString::Format( _( "%s: %d, smallest %s, largest %s" ), aKind, static_cast<int>( aRings.size() ),
                                  length( smallest, aOptions.units ), length( largest, aOptions.units ) );

        if( aMinimumAllowed )
        {
            const int tooSmall = static_cast<int>( std::count_if( aRings.begin(), aRings.end(),
                                                                  [&]( int aRing )
                                                                  {
                                                                      return aRing < *aMinimumAllowed;
                                                                  } ) );

            line += wxString::Format( _( ", %d below the %s minimum" ), tooSmall,
                                      length( *aMinimumAllowed, aOptions.units ) );
        }

        lines.push_back( line );
    };

    std::vector<int> viaRings;

    for( const PCB_VIA* via : aItems.vias )
        viaRings.push_back( ( via->GetWidth( via->TopLayer() ) - via->GetDrillValue() ) / 2 );

    summarize( _( "Vias" ), viaRings, aBoard.GetDesignSettings().m_ViasMinAnnularWidth );

    std::vector<int> padRings;

    for( const PAD* pad : aItems.pads )
    {
        if( !pad->HasHole() || pad->GetAttribute() != PAD_ATTRIB::PTH )
            continue;

        const VECTOR2I size = pad->GetSize( PADSTACK::ALL_LAYERS );
        const VECTOR2I drill = pad->GetDrillSize();

        padRings.push_back( std::min( size.x - drill.x, size.y - drill.y ) / 2 );
    }

    summarize( _( "Plated pads" ), padRings, std::nullopt );

    if( lines.empty() )
        lines.push_back( _( "No plated holes" ) );

    return lines;
}


std::vector<wxString> maskAndPasteExpansions( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                              const REPORT_ITEMS& aItems )
{
    const BOARD_DESIGN_SETTINGS& settings = aBoard.GetDesignSettings();

    int maskOverrides = 0;
    int pasteOverrides = 0;
    int pasteRatioOverrides = 0;

    for( const PAD* pad : aItems.pads )
    {
        maskOverrides += pad->GetLocalSolderMaskMargin().has_value() ? 1 : 0;
        pasteOverrides += pad->GetLocalSolderPasteMargin().has_value() ? 1 : 0;
        pasteRatioOverrides += pad->GetLocalSolderPasteMarginRatio().has_value() ? 1 : 0;
    }

    return { wxString::Format( _( "Solder mask expansion (design rule): %s" ),
                               length( settings.m_SolderMaskExpansion, aOptions.units ) ),
             wxString::Format( _( "Solder paste expansion (design rule): %s" ),
                               length( settings.m_SolderPasteMargin, aOptions.units ) ),
             wxString::Format( _( "Solder paste ratio (design rule): %s%%" ),
                               wxString::FromCDouble( settings.m_SolderPasteMarginRatio * 100.0, 1 ) ),
             wxString::Format( _( "Pads with their own mask expansion: %d of %d" ), maskOverrides,
                               static_cast<int>( aItems.pads.size() ) ),
             wxString::Format( _( "Pads with their own paste expansion: %d" ), pasteOverrides ),
             wxString::Format( _( "Pads with their own paste ratio: %d" ), pasteRatioOverrides ) };
}

std::vector<wxString> ruleViolations( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions )
{
    // The markers are what the last Design Rule Check run left on the board: not checked again here
    auto isIncluded = [&]( const PCB_MARKER* aMarker )
    {
        if( !aOptions.isSelectedOnly )
            return true;

        for( const KIID& id : aMarker->GetRCItem()->GetIDs() )
        {
            const BOARD_ITEM* item = aBoard.ResolveItem( id, true );

            if( !item )
                continue;

            if( aOptions.selection.count( item ) )
                return true;

            const BOARD_ITEM* parent = item->GetParentFootprint();

            if( parent && aOptions.selection.count( parent ) )
                return true;
        }

        return false;
    };

    int                     errors = 0;
    int                     warnings = 0;
    int                     excluded = 0;
    std::map<wxString, int> byKind;

    for( const PCB_MARKER* marker : aBoard.Markers() )
    {
        if( !marker->GetRCItem() || !isIncluded( marker ) )
            continue;

        if( marker->IsExcluded() )
        {
            ++excluded;
            continue;
        }

        if( marker->GetSeverity() == RPT_SEVERITY_WARNING )
            ++warnings;
        else
            ++errors;

        byKind[marker->GetRCItem()->GetErrorText( true )]++;
    }

    std::vector<wxString> lines;

    if( errors + warnings + excluded == 0 )
    {
        lines.push_back( _( "No violations on the board. Run Design Rule Check to bring this up to date." ) );
        return lines;
    }

    lines.push_back( wxString::Format( _( "Errors: %d, warnings: %d, excluded: %d" ), errors, warnings, excluded ) );

    for( const auto& [kind, count] : byKind )
        lines.push_back( wxString::Format( wxS( "%s: %d" ), kind, count ) );

    return lines;
}


std::vector<wxString> netLengths( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions,
                                  const REPORT_ITEMS& aItems )
{
    std::set<int>        netCodes;
    const std::set<int>* only = nullptr;

    if( aOptions.isSelectedOnly )
    {
        for( const PAD* pad : aItems.pads )
            netCodes.insert( pad->GetNetCode() );

        for( const PCB_VIA* via : aItems.vias )
            netCodes.insert( via->GetNetCode() );

        for( const PCB_TRACK* track : aItems.tracks )
            netCodes.insert( track->GetNetCode() );

        only = &netCodes;
    }

    std::vector<NET_STATUS> statuses = CollectNetStatus( aBoard, only );

    std::vector<wxString> lines;

    if( statuses.empty() )
    {
        lines.push_back( _( "No nets" ) );
        return lines;
    }

    // Longest first, as a person hunting the long nets reads them
    std::stable_sort( statuses.begin(), statuses.end(),
                      []( const NET_STATUS& aFirst, const NET_STATUS& aSecond )
                      {
                          return aFirst.routedLength > aSecond.routedLength;
                      } );

    int64_t total = 0;

    for( const NET_STATUS& status : statuses )
        total += status.routedLength;

    lines.push_back( wxString::Format( _( "Nets: %d, total routed length %s" ), static_cast<int>( statuses.size() ),
                                       length( total, aOptions.units ) ) );

    for( const NET_STATUS& status : statuses )
    {
        lines.push_back( wxString::Format( _( "%s: %s (%d pads, %d vias)" ), status.name,
                                           length( status.routedLength, aOptions.units ), status.padCount,
                                           status.viaCount ) );
    }

    return lines;
}


std::vector<wxString> holeToHoleDistances( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions )
{
    const HOLE_SPACING spacing = FindSmallestHoleSpacing( aBoard, aOptions );

    std::vector<wxString> lines;

    lines.push_back( wxString::Format( _( "Drilled holes: %d" ), spacing.holeCount ) );

    if( spacing.isFound )
    {
        lines.push_back( wxString::Format( _( "Smallest hole to hole distance: %s, between %s and %s" ),
                                           length( spacing.distance, aOptions.units ), spacing.first,
                                           spacing.second ) );
    }
    else
    {
        lines.push_back( _( "Fewer than two holes: no hole to hole distance" ) );
    }

    const int minimum = aBoard.GetDesignSettings().m_HoleToHoleMin;

    lines.push_back( wxString::Format( _( "Hole to hole rule minimum: %s" ), length( minimum, aOptions.units ) ) );

    // What the last Design Rule Check found is its own to say
    int tooClose = 0;
    int colocated = 0;

    for( const PCB_MARKER* marker : aBoard.Markers() )
    {
        if( marker->IsExcluded() || !marker->GetRCItem() )
            continue;

        tooClose += marker->GetRCItem()->GetErrorCode() == DRCE_DRILLED_HOLES_TOO_CLOSE ? 1 : 0;
        colocated += marker->GetRCItem()->GetErrorCode() == DRCE_DRILLED_HOLES_COLOCATED ? 1 : 0;
    }

    lines.push_back( wxString::Format( _( "Design Rule Check: %d holes too close, %d at the same place" ), tooClose,
                                       colocated ) );

    return lines;
}


std::vector<wxString> stackupThicknesses( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions )
{
    const BOARD_STACKUP& stackup = aBoard.GetDesignSettings().GetStackupDescriptor();

    std::vector<wxString> lines;

    for( const BOARD_STACKUP_ITEM* item : stackup.GetList() )
    {
        if( !item->IsEnabled() )
            continue;

        const wxString name = item->GetType() == BS_ITEM_TYPE_DIELECTRIC ? item->FormatDielectricLayerName()
                                                                         : aBoard.GetLayerName( item->GetBrdLayerId() );

        for( int sublayer = 0; sublayer < item->GetSublayersCount(); ++sublayer )
        {
            wxString line = name;

            if( item->GetSublayersCount() > 1 )
                line += wxString::Format( wxS( " (%d/%d)" ), sublayer + 1, item->GetSublayersCount() );

            line += wxString::Format( wxS( ": %s" ), length( item->GetThickness( sublayer ), aOptions.units ) );
            lines.push_back( line );
        }
    }

    if( lines.empty() )
    {
        lines.push_back( _( "The board has no stackup layers" ) );
        return lines;
    }

    lines.push_back( wxString::Format( _( "Total of the stackup: %s" ),
                                       length( stackup.BuildBoardThicknessFromStackup(), aOptions.units ) ) );
    lines.push_back( wxString::Format( _( "Board thickness setting: %s" ),
                                       length( aBoard.GetDesignSettings().GetBoardThickness(), aOptions.units ) ) );

    return lines;
}
} // namespace


wxString BuildBoardReport( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions )
{
    const REPORT_ITEMS items = gatherItems( aBoard, aOptions );

    wxString report = aOptions.isSelectedOnly ? _( "Board Report (selected objects only)\n" ) : _( "Board Report\n" );

    for( BOARD_REPORT_ITEM item : AllBoardReportItems() )
    {
        if( !aOptions.items.count( item ) )
            continue;

        switch( item )
        {
        case BOARD_REPORT_ITEM::BOARD_SPECIFICATIONS:
            addSection( report, item, specifications( aBoard, aOptions, items ) );
            break;
        case BOARD_REPORT_ITEM::LAYER_INFORMATION: addSection( report, item, layerInformation( aBoard ) ); break;
        case BOARD_REPORT_ITEM::LAYER_PAIRS: addSection( report, item, layerPairs( aBoard, items ) ); break;
        case BOARD_REPORT_ITEM::COPPER_AREA: addSection( report, item, copperArea( aBoard, aOptions, items ) ); break;
        case BOARD_REPORT_ITEM::HOLE_AND_SLOT_SIZES: addSection( report, item, holeSizes( aOptions, items ) ); break;
        case BOARD_REPORT_ITEM::ANNULAR_RINGS:
            addSection( report, item, annularRings( aBoard, aOptions, items ) );
            break;
        case BOARD_REPORT_ITEM::MASK_AND_PASTE_EXPANSIONS:
            addSection( report, item, maskAndPasteExpansions( aBoard, aOptions, items ) );
            break;
        case BOARD_REPORT_ITEM::RULE_VIOLATIONS: addSection( report, item, ruleViolations( aBoard, aOptions ) ); break;
        case BOARD_REPORT_ITEM::NET_LENGTHS: addSection( report, item, netLengths( aBoard, aOptions, items ) ); break;
        case BOARD_REPORT_ITEM::HOLE_TO_HOLE_DISTANCES:
            addSection( report, item, holeToHoleDistances( aBoard, aOptions ) );
            break;
        case BOARD_REPORT_ITEM::STACKUP_THICKNESSES:
            addSection( report, item, stackupThicknesses( aBoard, aOptions ) );
            break;
        }
    }

    return report;
}

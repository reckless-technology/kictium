/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include "pcb_measure_model.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <memory>

#include <wx/intl.h>

#include <base_units.h>
#include <board_item.h>
#include <footprint.h>
#include <geometry/shape.h>
#include <layer_ids.h>
#include <pad.h>
#include <pcb_track.h>
#include <zone.h>

#include <kiplatform/reckless_palette.h>


double MEASURE_DISTANCE_RESULT::Distance() const
{
    return ( VECTOR2D( end ) - VECTOR2D( start ) ).EuclideanNorm();
}


int MEASURE_DISTANCE_RESULT::DeltaX() const
{
    return std::abs( end.x - start.x );
}


int MEASURE_DISTANCE_RESULT::DeltaY() const
{
    return std::abs( end.y - start.y );
}


namespace
{
/// A number with at most three decimals and no trailing zeros, in the C locale
wxString trimmedNumber( double aValue )
{
    wxString text = wxString::FromCDouble( aValue, 3 );

    if( text.Contains( wxS( "." ) ) )
    {
        while( text.EndsWith( wxS( "0" ) ) )
            text.RemoveLast();

        if( text.EndsWith( wxS( "." ) ) )
            text.RemoveLast();
    }

    if( text == wxS( "-0" ) )
        text = wxS( "0" );

    return text;
}
} // namespace


wxString FormatMeasureValue( double aValue, EDA_UNITS aCurrentUnits )
{
    const wxString mm = trimmedNumber( aValue / pcbIUScale.IU_PER_MM ) + wxS( "mm" );
    const wxString mil = trimmedNumber( aValue / pcbIUScale.IU_PER_MILS ) + wxS( "mil" );

    if( aCurrentUnits == EDA_UNITS::MM )
        return mm + wxS( " (" ) + mil + wxS( ")" );

    return mil + wxS( " (" ) + mm + wxS( ")" );
}


wxString FormatMeasureValueInUnit( double aValue, EDA_UNITS aCurrentUnits )
{
    if( aCurrentUnits == EDA_UNITS::MM )
        return trimmedNumber( aValue / pcbIUScale.IU_PER_MM ) + wxS( "mm" );

    return trimmedNumber( aValue / pcbIUScale.IU_PER_MILS ) + wxS( "mil" );
}


wxString BuildMeasureDistanceHeadsUpLine( const MEASURE_DISTANCE_RESULT& aResult, EDA_UNITS aUnits )
{
    return wxString::Format( wxS( "Distance:%s  Dx:%s  Dy:%s" ), FormatMeasureValue( aResult.Distance(), aUnits ),
                             FormatMeasureValue( aResult.DeltaX(), aUnits ),
                             FormatMeasureValue( aResult.DeltaY(), aUnits ) );
}


std::vector<wxString> BuildMeasureDistanceBoxLines( const MEASURE_DISTANCE_RESULT& aResult, EDA_UNITS aUnits )
{
    return { wxString::Format( _( "Distance: %s" ), FormatMeasureValue( aResult.Distance(), aUnits ) ),
             wxString::Format( _( "X Distance: %s" ), FormatMeasureValue( aResult.DeltaX(), aUnits ) ),
             wxString::Format( _( "Y Distance: %s" ), FormatMeasureValue( aResult.DeltaY(), aUnits ) ), wxEmptyString,
             _( "Press Shift+C to clear previous measurements" ) };
}


std::vector<wxString> BuildHeadsUpMeasureLines( const HEADS_UP_MEASURE& aMeasure, EDA_UNITS aUnits )
{
    std::vector<wxString> lines;

    if( !aMeasure.prompt.IsEmpty() )
        lines.push_back( aMeasure.prompt );

    if( aMeasure.distance )
        lines.push_back( BuildMeasureDistanceHeadsUpLine( *aMeasure.distance, aUnits ) );

    return lines;
}


namespace
{
/// The layer a pair of items is measured on
void chooseLayers( const BOARD_ITEM& aFirst, const BOARD_ITEM& aSecond, PCB_LAYER_ID aPreferred,
                   PCB_LAYER_ID& aLayerOfFirst, PCB_LAYER_ID& aLayerOfSecond )
{
    const LSET firstLayers = aFirst.GetLayerSet();
    const LSET secondLayers = aSecond.GetLayerSet();

    if( aPreferred != UNDEFINED_LAYER && firstLayers.test( aPreferred ) && secondLayers.test( aPreferred ) )
    {
        aLayerOfFirst = aLayerOfSecond = aPreferred;
        return;
    }

    LSET common = firstLayers & secondLayers;

    if( ( common & LSET::AllCuMask() ).any() )
        common &= LSET::AllCuMask();

    if( common.any() )
    {
        aLayerOfFirst = aLayerOfSecond = common.Seq().front();
        return;
    }

    aLayerOfFirst = firstLayers.any() ? firstLayers.Seq().front() : UNDEFINED_LAYER;
    aLayerOfSecond = secondLayers.any() ? secondLayers.Seq().front() : UNDEFINED_LAYER;
}
} // namespace


std::optional<MEASURE_CLEARANCE_RESULT> MeasureClearance( const BOARD_ITEM& aFirst, const BOARD_ITEM& aSecond,
                                                          PCB_LAYER_ID aPreferredLayer )
{
    MEASURE_CLEARANCE_RESULT result;

    chooseLayers( aFirst, aSecond, aPreferredLayer, result.layerOfFirst, result.layerOfSecond );

    std::shared_ptr<SHAPE> firstShape = aFirst.GetEffectiveShape( result.layerOfFirst );
    std::shared_ptr<SHAPE> secondShape = aSecond.GetEffectiveShape( result.layerOfSecond );

    if( !firstShape || !secondShape )
        return std::nullopt;

    // A clearance larger than any board makes Collide() report the distance whatever it is
    constexpr int everything = 1000000000;
    int           actual = 0;

    if( !firstShape->Collide( secondShape.get(), everything, &actual, nullptr ) )
        return std::nullopt;

    result.distance = actual;

    // Touching or overlapping shapes have no gap to draw between: the line is a point
    if( !firstShape->NearestPoints( secondShape.get(), result.pointOnFirst, result.pointOnSecond ) )
        result.pointOnFirst = result.pointOnSecond = firstShape->Centre();

    return result;
}


wxString DescribeMeasuredItem( const BOARD_ITEM& aItem, PCB_LAYER_ID aLayer, const VECTOR2D& aDisplayPosition,
                               EDA_UNITS aUnits )
{
    wxString name;

    switch( aItem.Type() )
    {
    case PCB_PAD_T:
    {
        const PAD&       pad = static_cast<const PAD&>( aItem );
        const FOOTPRINT* footprint = pad.GetParentFootprint();

        name = wxString::Format( _( "Pad %s-%s" ), footprint ? footprint->GetReference() : wxString(),
                                 pad.GetNumber() );
        break;
    }
    case PCB_VIA_T: name = _( "Via" ); break;
    case PCB_TRACE_T: name = _( "Track" ); break;
    case PCB_ARC_T: name = _( "Arc" ); break;
    case PCB_ZONE_T: name = _( "Region" ); break;
    case PCB_FOOTPRINT_T:
        name = wxString::Format( _( "Component %s" ), static_cast<const FOOTPRINT&>( aItem ).GetReference() );
        break;
    case PCB_SHAPE_T: name = _( "Graphic" ); break;
    default: name = aItem.GetFriendlyName(); break;
    }

    auto coordinate = [&]( double aValue )
    {
        wxString text = trimmedNumber( aUnits == EDA_UNITS::MM ? aValue / pcbIUScale.IU_PER_MM
                                                               : aValue / pcbIUScale.IU_PER_MILS );
        return text + ( aUnits == EDA_UNITS::MM ? wxS( "mm" ) : wxS( "mil" ) );
    };

    wxString layerName;

    if( ( aItem.GetLayerSet() & LSET::AllCuMask() ).count() > 1 )
        layerName = _( "Multi-Layer" );
    else if( aLayer != UNDEFINED_LAYER )
        layerName = aItem.GetLayerName( aLayer );
    else
        layerName = aItem.GetLayerName();

    return wxString::Format( _( "%s(%s,%s) on %s" ), name, coordinate( aDisplayPosition.x ),
                             coordinate( aDisplayPosition.y ), layerName );
}


std::vector<wxString> BuildClearanceBoxLines( const wxString& aFirstDescription, const wxString& aSecondDescription,
                                              int aDistance, EDA_UNITS aUnits )
{
    return { wxString::Format( _( "Clearance between %s and %s" ), aFirstDescription, aSecondDescription ),
             FormatMeasureValue( aDistance, aUnits ) };
}


std::vector<MEASURE_TAG> BuildDistanceTags( const MEASURE_DISTANCE_RESULT& aResult )
{
    const VECTOR2I corner( aResult.end.x, aResult.start.y );

    return { { MEASURE_TAG::KIND::LINE, aResult.start, aResult.end },
             { MEASURE_TAG::KIND::DIMENSION, aResult.start, corner },
             { MEASURE_TAG::KIND::DIMENSION, corner, aResult.end } };
}


std::vector<MEASURE_TAG> BuildClearanceTags( const MEASURE_CLEARANCE_RESULT& aResult )
{
    return { { MEASURE_TAG::KIND::LINE, aResult.pointOnFirst, aResult.pointOnSecond } };
}


wxString BuildMeasureTagText( const MEASURE_TAG& aTag, EDA_UNITS aUnits )
{
    const double length = ( VECTOR2D( aTag.end ) - VECTOR2D( aTag.start ) ).EuclideanNorm();

    return FormatMeasureValue( length, aUnits );
}


namespace
{
KIGFX::COLOR4D fromHex( unsigned aHex )
{
    return KIGFX::COLOR4D( ( ( aHex >> 16 ) & 0xff ) / 255.0, ( ( aHex >> 8 ) & 0xff ) / 255.0, ( aHex & 0xff ) / 255.0,
                           1.0 );
}


double linearized( double aChannel )
{
    return aChannel <= 0.04045 ? aChannel / 12.92 : std::pow( ( aChannel + 0.055 ) / 1.055, 2.4 );
}


double relativeLuminance( const KIGFX::COLOR4D& aColor )
{
    return 0.2126 * linearized( aColor.r ) + 0.7152 * linearized( aColor.g ) + 0.0722 * linearized( aColor.b );
}
} // namespace


double ContrastRatio( const KIGFX::COLOR4D& aFirst, const KIGFX::COLOR4D& aSecond )
{
    const double first = relativeLuminance( aFirst );
    const double second = relativeLuminance( aSecond );

    return ( std::max( first, second ) + 0.05 ) / ( std::min( first, second ) + 0.05 );
}


MEASURE_TAG_COLORS MeasureTagColors( const KIGFX::COLOR4D& aBackground )
{
    using namespace KIPLATFORM::RECKLESS_PALETTE;

    // The dimension tags are always the palette's grayed text, the palette's middle step: 3.5:1 from the cream ink and
    // 3.6:1 from the panel color, and at least 3:1 from the dark canvas and from white
    if( relativeLuminance( aBackground ) < 0.18 )
        return { fromHex( INK ), fromHex( DISABLED_TEXT ) };

    return { fromHex( PANEL ), fromHex( DISABLED_TEXT ) };
}

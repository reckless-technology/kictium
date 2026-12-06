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

#include "drc_violation_text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <board.h>
#include <board_connected_item.h>
#include <footprint.h>
#include <i18n_utility.h>
#include <layer_ids.h>
#include <lset.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <wx/intl.h>

#include <drc/drc_violation_index.h>
#include <drc/rule_editor/drc_rule_kinds.h>


namespace
{
/// \a aValue to \a aDecimals places with trailing zeros dropped, built from integers so no locale applies
wxString trimmedNumber( double aValue, int aDecimals )
{
    double    scale = std::pow( 10.0, aDecimals );
    long long scaled = std::llround( std::fabs( aValue ) * scale );
    long long whole = scaled / static_cast<long long>( scale );
    long long fraction = scaled % static_cast<long long>( scale );

    wxString text;

    if( aValue < 0 && scaled != 0 )
        text += wxS( "-" );

    text += wxString::Format( wxS( "%lld" ), whole );

    if( fraction != 0 )
    {
        wxString digits = wxString::Format( wxS( "%0*lld" ), aDecimals, fraction );

        while( digits.EndsWith( wxS( "0" ) ) )
            digits.RemoveLast();

        text += wxS( "." ) + digits;
    }

    return text;
}


/// Internal units per unit, its suffix and decimals
struct UNIT_FORM
{
    double   m_internalUnitsPerUnit;
    wxString m_suffix;
    int      m_decimals;
};


UNIT_FORM unitForm( EDA_UNITS aUnits )
{
    switch( aUnits )
    {
    case EDA_UNITS::MILS: return { pcbIUScale.IU_PER_MILS, wxS( "mil" ), 3 };
    case EDA_UNITS::INCH: return { pcbIUScale.IU_PER_MILS * 1000.0, wxS( "in" ), 5 };
    case EDA_UNITS::UM: return { pcbIUScale.IU_PER_MM / 1000.0, wxS( "um" ), 1 };
    default: return { pcbIUScale.IU_PER_MM, wxS( "mm" ), 4 };
    }
}


wxString layerText( const BOARD_ITEM* aItem )
{
    const BOARD* board = aItem->GetBoard();
    LSET         copper = aItem->GetLayerSet() & LSET::AllCuMask();

    auto name = [&]( PCB_LAYER_ID aLayer )
    {
        return board ? board->GetLayerName( aLayer ) : LSET::Name( aLayer );
    };

    if( copper.count() > 1 )
    {
        LSEQ stack = copper.CuStack();
        return name( stack.front() ) + wxS( " - " ) + name( stack.back() );
    }

    if( copper.count() == 1 )
        return name( copper.CuStack().front() );

    return name( aItem->GetLayer() );
}


wxString objectName( const BOARD_ITEM* aItem )
{
    switch( aItem->Type() )
    {
    case PCB_TRACE_T: return _( "Track" );
    case PCB_ARC_T: return _( "Arc" );
    case PCB_VIA_T: return _( "Via" );

    case PCB_PAD_T:
    {
        const PAD*       pad = static_cast<const PAD*>( aItem );
        const FOOTPRINT* parent = pad->GetParentFootprint();
        wxString         text = _( "Pad" );

        if( parent )
            text += wxS( " " ) + parent->GetReference() + wxS( "-" ) + pad->GetNumber();
        else if( !pad->GetNumber().IsEmpty() )
            text += wxS( " " ) + pad->GetNumber();

        return text;
    }

    case PCB_FOOTPRINT_T: return _( "Component" ) + wxS( " " ) + static_cast<const FOOTPRINT*>( aItem )->GetReference();
    case PCB_ZONE_T: return _( "Polygon" );
    default: return aItem->GetTypeDesc();
    }
}


wxString lessOrGreater( const DRC_MEASUREMENT& aMeasurement )
{
    return aMeasurement.m_actual > aMeasurement.m_required ? wxS( ">" ) : wxS( "<" );
}


/// The objects of a violation, main then auxiliary, skipping an id that no longer resolves
std::vector<DRC_VIOLATION_TEXT::OBJECT> objectsOf( const DRC_ITEM& aViolation, const BOARD& aBoard )
{
    std::vector<DRC_VIOLATION_TEXT::OBJECT> objects;

    for( const KIID& id : { aViolation.GetMainItemID(), aViolation.GetAuxItemID() } )
    {
        if( id == niluuid )
            continue;

        if( const BOARD_ITEM* item = aBoard.ResolveItem( id, true ) )
            objects.push_back( DRC_VIOLATION_TEXT::DescribeObject( item ) );
    }

    return objects;
}
} // namespace


namespace DRC_VIOLATION_TEXT
{
OBJECT DescribeObject( const BOARD_ITEM* aItem )
{
    OBJECT object;
    object.m_type = objectName( aItem );
    object.m_layers = layerText( aItem );
    object.m_position = aItem->GetCenter();

    if( const BOARD_CONNECTED_ITEM* connected = dynamic_cast<const BOARD_CONNECTED_ITEM*>( aItem ) )
        object.m_net = connected->GetNetname();

    return object;
}


wxString FormatLength( double aInternalUnits, EDA_UNITS aUnits )
{
    UNIT_FORM form = unitForm( aUnits );
    return trimmedNumber( aInternalUnits / form.m_internalUnitsPerUnit, form.m_decimals ) + form.m_suffix;
}


wxString FormatPosition( const VECTOR2I& aPosition, EDA_UNITS aUnits, bool aSpaced )
{
    return wxS( "(" ) + FormatLength( aPosition.x, aUnits ) + ( aSpaced ? wxS( ", " ) : wxS( "," ) )
           + FormatLength( aPosition.y, aUnits ) + wxS( ")" );
}


wxString FormatMeasuredValue( double aValue, DRC_MEASUREMENT::TYPE aType, EDA_UNITS aUnits )
{
    UNIT_FORM form = unitForm( aUnits );

    switch( aType )
    {
    case DRC_MEASUREMENT::TYPE::DISTANCE: return FormatLength( aValue, aUnits );

    case DRC_MEASUREMENT::TYPE::AREA:
        return trimmedNumber( aValue / ( form.m_internalUnitsPerUnit * form.m_internalUnitsPerUnit ), form.m_decimals )
               + form.m_suffix + wxS( "²" );

    case DRC_MEASUREMENT::TYPE::VOLUME:
        return trimmedNumber( aValue / std::pow( form.m_internalUnitsPerUnit, 3.0 ), form.m_decimals ) + form.m_suffix
               + wxS( "³" );

    case DRC_MEASUREMENT::TYPE::TIME: return trimmedNumber( aValue, 3 ) + wxS( "ps" );
    case DRC_MEASUREMENT::TYPE::DEGREES: return trimmedNumber( aValue, 3 ) + wxS( "°" );
    default: return trimmedNumber( aValue, 4 );
    }
}


wxString FormatMeasurement( const DRC_MEASUREMENT& aMeasurement, EDA_UNITS aUnits )
{
    return wxS( "(" ) + FormatMeasuredValue( aMeasurement.m_actual, aMeasurement.m_type, aUnits ) + wxS( " " )
           + lessOrGreater( aMeasurement ) + wxS( " " )
           + FormatMeasuredValue( aMeasurement.m_required, aMeasurement.m_type, aUnits ) + wxS( ")" );
}


wxString KindName( const DRC_ITEM& aViolation )
{
    if( const DRC_RULE_KIND* kind = DRC_RULE_KINDS::ForViolationCode( aViolation.GetErrorCode() ) )
        return kind->GetLongName();

    return aViolation.GetErrorText( true );
}


wxString ClassText( const DRC_ITEM& aViolation )
{
    if( const DRC_RULE_KIND* kind = DRC_RULE_KINDS::ForViolationCode( aViolation.GetErrorCode() ) )
        return DRC_RULE_KINDS::ViolationClassText( *kind );

    if( const DRC_CHECK_ROW* row = DRC_RULE_KINDS::CheckRowForViolationCode( aViolation.GetErrorCode() ) )
        return row->GetName() + _( " Violation" );

    return aViolation.GetErrorText( true ) + _( " Violation" );
}


wxString HoverLine( const DRC_ITEM& aViolation, const BOARD& aBoard, EDA_UNITS aUnits )
{
    wxString text = KindName( aViolation );

    if( aViolation.GetMeasurement().has_value() )
        text += wxS( " " ) + FormatMeasurement( *aViolation.GetMeasurement(), aUnits );

    std::vector<OBJECT> objects = objectsOf( aViolation, aBoard );

    for( size_t i = 0; i < objects.size(); ++i )
    {
        text += i == 0 ? ( objects.size() > 1 ? _( " Between " ) : wxString( wxS( " " ) ) ) : _( " And " );
        text += objects[i].m_type + _( " on " ) + objects[i].m_layers;
    }

    return text;
}


wxString MessageText( const DRC_ITEM& aViolation, const BOARD& aBoard, EDA_UNITS aUnits )
{
    wxString text = KindName( aViolation ) + wxS( ":" );

    if( aViolation.GetMeasurement().has_value() )
        text += wxS( " " ) + FormatMeasurement( *aViolation.GetMeasurement(), aUnits );

    std::vector<OBJECT> objects = objectsOf( aViolation, aBoard );

    for( size_t i = 0; i < objects.size(); ++i )
    {
        text += i == 0 ? ( objects.size() > 1 ? _( " Between " ) : wxString( wxS( " " ) ) ) : _( " And " );
        text += objects[i].m_type + FormatPosition( objects[i].m_position, aUnits ) + _( " on " ) + objects[i].m_layers;
    }

    return text;
}


wxString ObjectDetailLine( const OBJECT& aObject, EDA_UNITS aUnits )
{
    wxString text = aObject.m_type + _( " on " ) + aObject.m_layers;

    if( !aObject.m_net.IsEmpty() )
        text += wxS( ", " ) + _( "net" ) + wxS( " " ) + aObject.m_net;

    return text + wxS( ", " ) + _( "at" ) + wxS( " " ) + FormatPosition( aObject.m_position, aUnits, true );
}


std::vector<wxString> HoverLines( const DRC_VIOLATION_INDEX& aIndex, const BOARD& aBoard, const KIID& aItemId,
                                  EDA_UNITS aUnits, int aLimit )
{
    return HoverLines( aIndex, aBoard, std::vector<KIID>{ aItemId }, aUnits, aLimit );
}


std::vector<wxString> HoverLines( const DRC_VIOLATION_INDEX& aIndex, const BOARD& aBoard,
                                  const std::vector<KIID>& aItemIds, EDA_UNITS aUnits, int aLimit )
{
    std::vector<const PCB_MARKER*> markers;

    for( const KIID& id : aItemIds )
    {
        for( const PCB_MARKER* marker : aIndex.MarkersFor( id ) )
        {
            if( std::find( markers.begin(), markers.end(), marker ) == markers.end() )
                markers.push_back( marker );
        }
    }

    std::vector<wxString> lines;

    for( size_t i = 0; i < markers.size(); ++i )
    {
        if( static_cast<int>( i ) >= aLimit )
        {
            lines.push_back( wxString::Format( _( "and %d more" ), static_cast<int>( markers.size() - i ) ) );
            break;
        }

        lines.push_back( HoverLine( *DRC_VIOLATION_INDEX::RecordOf( markers[i] ), aBoard, aUnits ) );
    }

    return lines;
}


wxString RuleText( const DRC_RULE_IDENTITY& aIdentity )
{
    switch( aIdentity.m_kind )
    {
    case DRC_RULE_IDENTITY::KIND::CUSTOM_RULE:
    case DRC_RULE_IDENTITY::KIND::OTHER_IMPLICIT: return _( "Rule:" ) + wxS( " " ) + aIdentity.m_name;
    case DRC_RULE_IDENTITY::KIND::NET_CLASS: return _( "Net class:" ) + wxS( " " ) + aIdentity.m_name;
    case DRC_RULE_IDENTITY::KIND::BOARD_DEFAULT: return _( "Rule: board setup default" );
    case DRC_RULE_IDENTITY::KIND::NONE: break;
    }

    return wxString();
}


std::vector<wxString> DetailLines( const DRC_ITEM& aViolation, const BOARD& aBoard, EDA_UNITS aUnits )
{
    std::vector<wxString> lines;

    wxString rule = RuleText( aViolation.GetRuleIdentity() );
    lines.push_back( rule.IsEmpty() ? _( "Rule:" ) + wxS( " " ) + _( "none" ) : rule );
    lines.push_back( _( "Kind:" ) + wxS( " " ) + KindName( aViolation ) );

    if( aViolation.GetMeasurement().has_value() )
    {
        const DRC_MEASUREMENT& measurement = *aViolation.GetMeasurement();

        lines.push_back( _( "Measured:" ) + wxS( " " )
                         + FormatMeasuredValue( measurement.m_actual, measurement.m_type, aUnits ) );
        lines.push_back( _( "Required:" ) + wxS( " " )
                         + ( measurement.m_actual > measurement.m_required ? wxS( "<= " ) : wxS( ">= " ) )
                         + FormatMeasuredValue( measurement.m_required, measurement.m_type, aUnits ) );
    }

    std::vector<OBJECT>   objects = objectsOf( aViolation, aBoard );
    std::vector<wxString> layers;

    for( size_t i = 0; i < objects.size(); ++i )
    {
        lines.push_back( wxString::Format( _( "Object %d:" ), static_cast<int>( i + 1 ) ) + wxS( " " )
                         + ObjectDetailLine( objects[i], aUnits ) );

        if( std::find( layers.begin(), layers.end(), objects[i].m_layers ) == layers.end() )
            layers.push_back( objects[i].m_layers );
    }

    if( !layers.empty() )
    {
        wxString joined;

        for( const wxString& layer : layers )
            joined += ( joined.IsEmpty() ? wxString() : wxString( wxS( ", " ) ) ) + layer;

        lines.push_back( _( "Layers:" ) + wxS( " " ) + joined );
    }

    return lines;
}


wxString MenuLabel( const DRC_ITEM& aViolation, int aNumber, EDA_UNITS aUnits )
{
    wxString text = wxString::Format( _( "Violation %d:" ), aNumber ) + wxS( " " ) + KindName( aViolation );

    if( aViolation.GetMeasurement().has_value() )
        text += wxS( " " ) + FormatMeasurement( *aViolation.GetMeasurement(), aUnits );

    return text;
}


} // namespace DRC_VIOLATION_TEXT

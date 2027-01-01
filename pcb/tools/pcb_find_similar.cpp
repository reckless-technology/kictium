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
 * or you may search the http://www.gnu.org/licenses/ website.
 */

#include <tools/pcb_find_similar.h>

#include <board.h>
#include <board_connected_item.h>
#include <drc/drc_rule_condition.h>
#include <find_similar.h>
#include <footprint.h>
#include <inspectable_impl.h>
#include <lset.h>
#include <pad.h>
#include <pcb_field.h>
#include <pcb_group.h>
#include <pcb_track.h>
#include <pcbexpr_evaluator.h>
#include <properties/property.h>
#include <properties/property_mgr.h>
#include <zone.h>

#include <wx/intl.h>


std::vector<EDA_ITEM*> CollectFindSimilarCandidates( BOARD* aBoard )
{
    std::vector<EDA_ITEM*> items;

    if( !aBoard )
        return items;

    for( PCB_TRACK* track : aBoard->Tracks() )
        items.push_back( track );

    for( FOOTPRINT* footprint : aBoard->Footprints() )
    {
        items.push_back( footprint );

        for( PAD* pad : footprint->Pads() )
            items.push_back( pad );

        for( PCB_FIELD* field : footprint->GetFields() )
            items.push_back( field );

        for( BOARD_ITEM* graphic : footprint->GraphicalItems() )
            items.push_back( graphic );

        for( ZONE* zone : footprint->Zones() )
            items.push_back( zone );
    }

    for( BOARD_ITEM* drawing : aBoard->Drawings() )
        items.push_back( drawing );

    for( ZONE* zone : aBoard->Zones() )
        items.push_back( zone );

    for( PCB_GROUP* group : aBoard->Groups() )
        items.push_back( group );

    return items;
}


namespace
{
/// A number as the expression language reads it: a point for a decimal, whatever the locale, with no trailing zeros.
wxString numberText( double aValue )
{
    wxString text = wxString::FromCDouble( aValue, 9 );

    if( text.Contains( wxS( "." ) ) )
    {
        text.erase( text.find_last_not_of( wxS( '0' ) ) + 1 );
        text.erase( text.find_last_not_of( wxS( '.' ) ) + 1 );
    }

    return text;
}


/// A string between quotes, with what would end it escaped
wxString quotedText( const wxString& aText )
{
    wxString text = aText;

    text.Replace( wxS( "\\" ), wxS( "\\\\" ) );
    text.Replace( wxS( "'" ), wxS( "\\'" ) );

    return wxS( "'" ) + text + wxS( "'" );
}


/// A length from board units, in millimeters
wxString lengthText( double aInternalUnits )
{
    return numberText( aInternalUnits / pcbIUScale.IU_PER_MM ) + wxS( "mm" );
}


/**
 * The template's value for a row as an expression literal, read the way the expression evaluator reads the property,
 * so that the two sides of the comparison are the same kind of number.  An empty text means the language cannot say it.
 */
wxString literalFor( const FIND_SIMILAR::ROW& aRow, EDA_ITEM* aTemplate )
{
    PROPERTY_BASE* property = aRow.m_property;

    if( aRow.m_name == wxS( "Net" ) )
    {
        if( BOARD_CONNECTED_ITEM* connected = dynamic_cast<BOARD_CONNECTED_ITEM*>( aTemplate ) )
            return quotedText( connected->GetNetname() );

        return wxEmptyString;
    }

    if( property->Name() == wxS( "Type" ) )
        return quotedText( ENUM_MAP<KICAD_T>::Instance().ToString( static_cast<KICAD_T>( aTemplate->Type() ) ) );

    const bool isLength =
            property->Display() == PROPERTY_DISPLAY::PT_COORD || property->Display() == PROPERTY_DISPLAY::PT_SIZE;

    // The evaluator reads an angle held in tenths of a degree in degrees
    const bool isDecidegrees = property->Display() == PROPERTY_DISPLAY::PT_DECIDEGREE;

    switch( PCBEXPR_VAR_REF::ClassifyProperty( property ) )
    {
    case PCBEXPR_PROPERTY_KIND::INT_KIND:
    {
        double value = aTemplate->Get<int>( property );

        if( isDecidegrees )
            return numberText( value / 10.0 ) + wxS( "deg" );

        return isLength ? lengthText( value ) : numberText( value );
    }

    case PCBEXPR_PROPERTY_KIND::OPTIONAL_INT:
    {
        std::optional<int> value = aTemplate->Get<std::optional<int>>( property );

        if( !value )
            return wxS( "null" );

        return isLength ? lengthText( *value ) : numberText( *value );
    }

    case PCBEXPR_PROPERTY_KIND::UNSIGNED: return numberText( aTemplate->Get<unsigned>( property ) );
    case PCBEXPR_PROPERTY_KIND::LONG_LONG:
        return numberText( static_cast<double>( aTemplate->Get<long long>( property ) ) );

    case PCBEXPR_PROPERTY_KIND::DOUBLE:
    {
        double value = aTemplate->Get<double>( property );

        return isLength ? lengthText( value ) : numberText( value );
    }

    case PCBEXPR_PROPERTY_KIND::OPTIONAL_DOUBLE:
    {
        std::optional<double> value = aTemplate->Get<std::optional<double>>( property );

        if( !value )
            return wxS( "null" );

        return isLength ? lengthText( *value ) : numberText( *value );
    }

    case PCBEXPR_PROPERTY_KIND::BOOL_KIND: return aTemplate->Get<bool>( property ) ? wxS( "1" ) : wxS( "0" );

    case PCBEXPR_PROPERTY_KIND::STRING: return quotedText( aTemplate->Get<wxString>( property ) );

    case PCBEXPR_PROPERTY_KIND::ENUM:
    {
        const wxAny& any = aTemplate->Get( property );
        PCB_LAYER_ID layer;
        wxString     text;

        if( ( property->Name() == wxS( "Layer" ) || property->Name() == wxS( "Layer Top" )
              || property->Name() == wxS( "Layer Bottom" ) )
            && any.GetAs<PCB_LAYER_ID>( &layer ) )
        {
            return quotedText( LSET::Name( layer ) );
        }

        if( any.GetAs<wxString>( &text ) )
            return quotedText( text );

        return wxEmptyString;
    }

    case PCBEXPR_PROPERTY_KIND::ANGLE:
        return numberText( aTemplate->Get<EDA_ANGLE>( property ).AsDegrees() ) + wxS( "deg" );

    case PCBEXPR_PROPERTY_KIND::COLOR: return quotedText( aTemplate->Get<COLOR4D>( property ).ToCSSString() );

    case PCBEXPR_PROPERTY_KIND::UNSUPPORTED: break;
    }

    return wxEmptyString;
}


/// The name the expression language gives a property: the netcode is a number, so the net is asked for by name
wxString fieldFor( const FIND_SIMILAR::ROW& aRow )
{
    if( aRow.m_name == wxS( "Net" ) )
        return wxS( "NetName" );

    wxString field = aRow.m_name;
    field.Replace( wxS( " " ), wxS( "_" ) );

    return field;
}


/// The footprint's own fields, which the language reads with getField() and only on the footprint itself
bool isFootprintField( const FIND_SIMILAR::ROW& aRow )
{
    return aRow.m_name == wxS( "Value" ) || aRow.m_name == wxS( "Datasheet" ) || aRow.m_name == wxS( "Description" );
}


/// The language reads letters, digits and underscores after the dot, so a name with a hyphen cannot be asked for
bool isExpressionName( const wxString& aField )
{
    for( wxUniChar character : aField )
    {
        const bool isLetter = ( character >= 'a' && character <= 'z' ) || ( character >= 'A' && character <= 'Z' );
        const bool isDigit = character >= '0' && character <= '9';

        if( !isLetter && !isDigit && character != '_' )
            return false;
    }

    return !aField.IsEmpty();
}
} // namespace


FIND_SIMILAR_EXPRESSION BuildFindSimilarExpression( const FIND_SIMILAR& aCriteria )
{
    FIND_SIMILAR_EXPRESSION result;

    for( const FIND_SIMILAR::ROW& row : aCriteria.Rows() )
    {
        if( row.m_mode == FIND_SIMILAR::MODE::ANY )
            continue;

        EDA_ITEM* source = aCriteria.GetTemplate();

        // A row from the template's footprint (a pad's component) reads the footprint
        if( row.m_property && !PROPERTY_MANAGER::Instance().GetProperty( source, row.m_name ) && source->GetParent() )
            source = source->GetParent();

        wxString literal = literalFor( row, source );

        if( literal.IsEmpty() || ( !isFootprintField( row ) && !isExpressionName( fieldFor( row ) ) ) )
        {
            result.m_skippedRows.push_back( row.m_name );
            continue;
        }

        const bool isSame = row.m_mode == FIND_SIMILAR::MODE::SAME;
        wxString   field = wxString::Format( wxS( "A.%s" ), fieldFor( row ) );
        wxString   clause;

        if( isFootprintField( row ) )
        {
            wxString name = row.m_name;
            name.Replace( wxS( "'" ), wxS( "\\'" ) );

            field = wxString::Format( wxS( "A.getField('%s')" ), name );
        }

        // An object without the property has no value to differ by, but the language calls its missing value different
        // from everything, so a "not" says the property is there as well
        const wxString isThere = field + wxS( " != null" );

        if( PCBEXPR_VAR_REF::ClassifyProperty( row.m_property ) == PCBEXPR_PROPERTY_KIND::BOOL_KIND )
        {
            // The language has no true and false: a yes is the property alone and a no is its negation
            const bool isYes = ( literal == wxS( "1" ) ) == isSame;

            clause = isYes ? field : wxS( "!" ) + field + wxS( " && " ) + isThere;
        }
        else if( isSame || literal == wxS( "null" ) )
        {
            clause = wxString::Format( wxS( "%s %s %s" ), field, isSame ? wxS( "==" ) : wxS( "!=" ), literal );
        }
        else
        {
            clause = wxString::Format( wxS( "%s != %s && %s" ), field, literal, isThere );
        }

        if( !result.m_text.IsEmpty() )
            result.m_text += wxS( " && " );

        // getField() answers an empty text for anything but a footprint
        if( isFootprintField( row ) )
            clause = wxS( "A.Type == 'Footprint' && " ) + clause;

        result.m_text += clause;
    }

    if( result.m_text.IsEmpty() )
        result.m_text = wxS( "true" );

    return result;
}


bool SelectByExpression( const wxString& aExpression, const std::vector<EDA_ITEM*>& aCandidates,
                         std::vector<EDA_ITEM*>& aMatches, wxString& aError )
{
    aMatches.clear();
    aError.clear();

    // A ratio or a count is a bare number, which this resolver (the one the old angle constraints used) lets through
    PCBEXPR_COMPILER compiler( new PCBEXPR_UNIT_RESOLVER( true ) );
    PCBEXPR_UCODE    ucode;
    PCBEXPR_CONTEXT  preflightContext( 0, F_Cu );

    compiler.SetErrorCallback(
            [&]( const wxString& aMessage, int aOffset [[maybe_unused]] )
            {
                aError += aMessage + wxS( "\n" );
            } );

    // The compiler reports an item it does not recognize and carries on, so a message is a failure too
    if( !compiler.Compile( aExpression, &ucode, &preflightContext ) || !aError.IsEmpty() )
    {
        if( aError.IsEmpty() )
            aError = _( "Syntax error in expression" );

        return false;
    }

    for( EDA_ITEM* candidate : aCandidates )
    {
        BOARD_ITEM* item = static_cast<BOARD_ITEM*>( candidate );

        // The properties do not depend on the layer, but a layer the object has is needed to run the expression
        PCB_LAYER_ID layer = item->GetLayer() == UNDEFINED_LAYER ? F_Cu : item->GetLayer();

        PCBEXPR_CONTEXT context( 0, layer );
        context.SetItems( item, nullptr );

        LIBEVAL::VALUE* value = ucode.Run( &context );

        if( value && value->AsDouble() != 0.0 )
            aMatches.push_back( candidate );
    }

    return true;
}

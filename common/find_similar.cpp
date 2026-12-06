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

#include <find_similar.h>

#include <algorithm>

#include <eda_draw_frame.h>
#include <eda_item.h>
#include <i18n_utility.h>
#include <properties/pg_properties.h>
#include <properties/property.h>
#include <properties/property_mgr.h>

#include <set>
#include <wx/intl.h>


namespace
{
const wxString kindPropertyName = wxS( "Type" );


/// A property is a row when the Properties panel would show it, or when it is the kind.
bool isListed( const PROPERTY_BASE* aProperty )
{
    if( aProperty->IgnoreValue() )
        return false;

    if( aProperty->Name() == kindPropertyName )
        return true;

    return !aProperty->IsHiddenFromPropertiesManager() && !aProperty->IsHiddenFromDesignEditors();
}


bool isAvailable( EDA_ITEM* aItem, PROPERTY_BASE* aProperty )
{
    return PROPERTY_MANAGER::Instance().IsAvailableFor( TYPE_HASH( *aItem ), aProperty, aItem );
}


/**
 * The property a row names on an object, and the object that has it: the object itself, or the footprint it sits in
 * when it has no such property of its own, which is how a query expression reads `A.Reference` on a pad.
 */
PROPERTY_BASE* resolveProperty( EDA_ITEM* aItem, const wxString& aName, EDA_ITEM*& aOwner )
{
    PROPERTY_MANAGER& propMgr = PROPERTY_MANAGER::Instance();
    PROPERTY_BASE*    property = propMgr.GetProperty( aItem, aName );

    aOwner = aItem;

    if( property )
        return property;

    EDA_ITEM* parent = aItem->GetParent();

    if( !parent || parent->Type() != PCB_FOOTPRINT_T )
        return nullptr;

    // The footprint's own fields: the expression language reads them only on the footprint
    if( aName == wxS( "Value" ) || aName == wxS( "Datasheet" ) || aName == wxS( "Description" ) )
        return nullptr;

    aOwner = parent;
    return propMgr.GetProperty( parent, aName );
}


/// The order Altium lists a kind's rows in; the rows it does not name follow, by name
const std::vector<wxString>& rowOrderFor( const EDA_ITEM* aTemplate )
{
    static const std::vector<wxString> none;

    static const std::vector<wxString> track = {
        _HKI( "Layer" ),      _HKI( "Net" ),     _HKI( "Soldermask Margin Override" ),
        _HKI( "Soldermask" ), _HKI( "Start X" ), _HKI( "Start Y" ),
        _HKI( "End X" ),      _HKI( "End Y" ),   _HKI( "Width" ),
        _HKI( "Locked" ),
    };

    static const std::vector<wxString> pad = {
        _HKI( "Net" ),
        _HKI( "Reference" ),
        _HKI( "Pad Number" ),
        _HKI( "Pad Type" ),
        _HKI( "Pin Type" ),
        _HKI( "Pad Shape" ),
        _HKI( "Size X" ),
        _HKI( "Size Y" ),
        _HKI( "Corner Radius Ratio" ),
        _HKI( "Hole Shape" ),
        _HKI( "Hole Size X" ),
        _HKI( "Hole Size Y" ),
        _HKI( "Fabrication Property" ),
        _HKI( "Soldermask Margin Override" ),
        _HKI( "Solderpaste Margin Override" ),
        _HKI( "Solderpaste Margin Ratio Override" ),
        _HKI( "Zone Connection Style" ),
        _HKI( "Thermal Relief Gap" ),
        _HKI( "Thermal Relief Spoke Width" ),
        _HKI( "Thermal Relief Spoke Angle" ),
        _HKI( "Pad To Die Delay" ),
        _HKI( "Position X" ),
        _HKI( "Position Y" ),
        _HKI( "Locked" ),
        _HKI( "Orientation" ),
    };

    switch( aTemplate->Type() )
    {
    case PCB_TRACE_T: return track;
    case PCB_PAD_T: return pad;
    default: return none;
    }
}


/// Rows Altium always lists for a kind although KiCad hides the property while it does not apply to the template
/// (a round pad has no height, a rectangular one no corner radius)
bool isListedWhenUnavailable( const EDA_ITEM* aTemplate, const PROPERTY_BASE* aProperty )
{
    if( aTemplate->Type() != PCB_PAD_T )
        return false;

    const wxString& name = aProperty->Name();

    return name == wxS( "Size Y" ) || name == wxS( "Corner Radius Ratio" ) || name == wxS( "Hole Size Y" );
}
} // namespace


bool FIND_SIMILAR::GetValue( const EDA_ITEM* aItem, PROPERTY_BASE* aProperty, wxVariant& aValue )
{
    const wxAny& any = aItem->Get( aProperty );
    bool         converted = false;

    if( aProperty->HasChoices() )
    {
        // Enums travel as their integers; wxAny has no conversion to a variant for them
        int asInt;
        converted = any.GetAs<int>( &asInt );

        if( converted )
            aValue = wxVariant( asInt );
    }

    if( !converted )
        converted = any.GetAs( &aValue );

    return converted && !aValue.IsNull();
}


double FIND_SIMILAR::KeepFractionFor( DISPLAY_MODE aMode )
{
    switch( aMode )
    {
    case DISPLAY_MODE::MASK: return 0.05;
    case DISPLAY_MODE::DIM: return 0.35;
    case DISPLAY_MODE::NORMAL: break;
    }

    return 1.0;
}


FIND_SIMILAR::GROUP FIND_SIMILAR::GroupFor( const PROPERTY_BASE& aProperty )
{
    if( aProperty.Name() == kindPropertyName )
        return GROUP::KIND;

    // The groups KiCad registers that say how an object is drawn or how it is shaped
    static const std::set<wxString> graphicalGroups = {
        _HKI( "Fill Style" ),     _HKI( "Text Properties" ),  _HKI( "Dimension Properties" ),
        _HKI( "Pin Display" ),    _HKI( "Image Properties" ), _HKI( "Barcode Properties" ),
        _HKI( "Pad Primitives" ), _HKI( "Technical Layers" ),
    };

    if( graphicalGroups.count( aProperty.Group() ) )
        return GROUP::GRAPHICAL;

    // The base properties belong to no group.  Where an object is and how big, which way, and whether it is locked are
    // what Altium lists as graphical.
    static const std::set<wxString> graphicalNames = {
        _HKI( "Position X" ), _HKI( "Position Y" ), _HKI( "Start X" ),   _HKI( "Start Y" ),       _HKI( "End X" ),
        _HKI( "End Y" ),      _HKI( "Width" ),      _HKI( "Height" ),    _HKI( "Size" ),          _HKI( "Orientation" ),
        _HKI( "Rotation" ),   _HKI( "Mirrored" ),   _HKI( "Locked" ),    _HKI( "Line Width" ),    _HKI( "Line Style" ),
        _HKI( "Line Color" ), _HKI( "Color" ),      _HKI( "Thickness" ), _HKI( "Corner Radius" ), _HKI( "Scale X" ),
        _HKI( "Scale Y" ),    _HKI( "Text Size" ),  _HKI( "Shape" ),     _HKI( "Filled" ),
    };

    if( graphicalNames.count( aProperty.Name() ) )
        return GROUP::GRAPHICAL;

    return GROUP::OBJECT_SPECIFIC;
}


wxString FIND_SIMILAR::GroupTitle( GROUP aGroup )
{
    switch( aGroup )
    {
    case GROUP::KIND: return _( "Kind" );
    case GROUP::OBJECT_SPECIFIC: return _( "Object Specific" );
    case GROUP::GRAPHICAL: return _( "Graphical" );
    }

    return wxEmptyString;
}


FIND_SIMILAR::FIND_SIMILAR( EDA_ITEM* aTemplate, const VALUE_FORMATTER& aFormatter ) :
        m_template( aTemplate )
{
    wxCHECK( aTemplate, /* void */ );

    PROPERTY_MANAGER& propMgr = PROPERTY_MANAGER::Instance();

    auto addRow = [&]( EDA_ITEM* aOwner, PROPERTY_BASE* aProperty, const wxString& aLabel )
    {
        // The property manager lists a property once for each class that registers it
        if( FindRow( aProperty->Name() ) )
            return;

        ROW row;

        if( !GetValue( aOwner, aProperty, row.m_templateValue ) )
            return;

        row.m_property = aProperty;
        row.m_name = aProperty->Name();
        row.m_label = aLabel;
        row.m_group = GroupFor( *aProperty );

        if( row.m_group == GROUP::KIND )
        {
            row.m_displayValue = aTemplate->GetFriendlyName();
            row.m_mode = MODE::SAME;
        }
        else if( aFormatter )
        {
            row.m_displayValue = aFormatter( aProperty, row.m_templateValue );
        }
        else
        {
            row.m_displayValue = row.m_templateValue.MakeString();
        }

        m_rows.push_back( std::move( row ) );
    };

    for( PROPERTY_BASE* property : propMgr.GetProperties( aTemplate ) )
    {
        if( !isListed( property ) )
            continue;

        if( isAvailable( aTemplate, property ) || isListedWhenUnavailable( aTemplate, property ) )
            addRow( aTemplate, property, wxEmptyString );
    }

    // What a footprint's child has from the footprint: a pad is on a component, and is locked with it
    if( EDA_ITEM* footprint = aTemplate->GetParent();
        footprint && footprint->Type() == PCB_FOOTPRINT_T && aTemplate->Type() == PCB_PAD_T )
    {
        for( const wxString& name : { wxString( _HKI( "Reference" ) ), wxString( _HKI( "Locked" ) ) } )
        {
            PROPERTY_BASE* property = propMgr.GetProperty( footprint, name );

            if( property && isAvailable( footprint, property ) )
                addRow( footprint, property, name == _HKI( "Reference" ) ? _( "Component" ) : wxString() );
        }
    }

    // The property manager hands the properties over in no fixed order, and the dialog is to look the same every time:
    // the kind's own order where Altium has one, then by name
    const std::vector<wxString>& order = rowOrderFor( aTemplate );

    auto rank = [&order]( const ROW& aRow ) -> size_t
    {
        auto found = std::find( order.begin(), order.end(), aRow.m_name );

        return static_cast<size_t>( found - order.begin() );
    };

    std::stable_sort( m_rows.begin(), m_rows.end(),
                      [&]( const ROW& aLeft, const ROW& aRight )
                      {
                          size_t leftRank = rank( aLeft );
                          size_t rightRank = rank( aRight );

                          if( leftRank != rightRank )
                              return leftRank < rightRank;

                          return aLeft.m_name < aRight.m_name;
                      } );
}


FIND_SIMILAR::ROW* FIND_SIMILAR::FindRow( const wxString& aPropertyName )
{
    for( ROW& row : m_rows )
    {
        if( row.m_name == aPropertyName )
            return &row;
    }

    return nullptr;
}


bool FIND_SIMILAR::HasCriteria() const
{
    for( const ROW& row : m_rows )
    {
        if( row.m_mode != MODE::ANY )
            return true;
    }

    return false;
}


bool FIND_SIMILAR::Matches( const EDA_ITEM* aCandidate ) const
{
    EDA_ITEM* candidate = const_cast<EDA_ITEM*>( aCandidate );

    for( const ROW& row : m_rows )
    {
        if( row.m_mode == MODE::ANY )
            continue;

        // An object without the property has no value to be the same as, or different from, unless the footprint it
        // sits in has it
        EDA_ITEM*      owner = candidate;
        PROPERTY_BASE* property = resolveProperty( candidate, row.m_name, owner );

        if( !property || !isAvailable( owner, property ) )
            return false;

        wxVariant value;

        if( !GetValue( owner, property, value ) )
            return false;

        bool isSame = value == row.m_templateValue;

        if( isSame != ( row.m_mode == MODE::SAME ) )
            return false;
    }

    return true;
}


std::vector<EDA_ITEM*> FIND_SIMILAR::Filter( const std::vector<EDA_ITEM*>& aCandidates ) const
{
    std::vector<EDA_ITEM*> matches;

    for( EDA_ITEM* candidate : aCandidates )
    {
        if( Matches( candidate ) )
            matches.push_back( candidate );
    }

    return matches;
}


FIND_SIMILAR::VALUE_FORMATTER FIND_SIMILAR::FormatterFor( EDA_DRAW_FRAME* aFrame )
{
    return [aFrame]( PROPERTY_BASE* aProperty, const wxVariant& aValue ) -> wxString
    {
        wxVariant     value = aValue;
        wxPGProperty* pgProperty = PGPropertyFactory( aProperty, aFrame );

        if( pgProperty )
        {
            wxString formatted = pgProperty->ValueToString( value );
            delete pgProperty;

            if( !formatted.IsEmpty() )
                return formatted;
        }

        return aValue.MakeString();
    };
}

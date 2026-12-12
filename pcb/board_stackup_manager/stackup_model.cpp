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


#include "stackup_model.h"
#include "stackup_validation.h"

#include <algorithm>
#include <cmath>

#include <board.h>
#include <board_design_settings.h>
#include <footprint.h>
#include <i18n_utility.h>
#include <locale_io.h>
#include <lset.h>
#include <pad.h>
#include <project.h>
#include <project/project_local_settings.h>
#include <richio.h>

#include "stackup_predefined_prms.h"


namespace
{
// One ounce of copper per square foot is 1.37 mil, 34.7 micrometers
constexpr double OUNCE_COPPER_MM = 0.0347;


double linearized( int aChannel )
{
    const double value = aChannel / 255.0;

    return value <= 0.04045 ? value / 12.92 : std::pow( ( value + 0.055 ) / 1.055, 2.4 );
}


STACKUP_ROW_KIND kindOf( BOARD_STACKUP_ITEM_TYPE aType )
{
    switch( aType )
    {
    case BS_ITEM_TYPE_DIELECTRIC: return STACKUP_ROW_KIND::DIELECTRIC;
    case BS_ITEM_TYPE_SOLDERMASK: return STACKUP_ROW_KIND::MASK;
    case BS_ITEM_TYPE_SILKSCREEN: return STACKUP_ROW_KIND::SILK;
    case BS_ITEM_TYPE_SOLDERPASTE: return STACKUP_ROW_KIND::PASTE;
    default: return STACKUP_ROW_KIND::COPPER;
    }
}


wxString materialText( const BOARD_STACKUP_ITEM& aItem, int aSublayer )
{
    if( !aItem.IsMaterialEditable() )
        return wxEmptyString;

    if( IsPrmSpecified( aItem.GetMaterial( aSublayer ) ) )
        return aItem.GetMaterial( aSublayer );

    return wxGetTranslation( NotSpecifiedPrm() );
}


wxString typeText( const BOARD_STACKUP_ITEM& aItem )
{
    if( aItem.GetTypeName() == KEY_COPPER )
        return _( "Copper" );

    if( aItem.GetTypeName() == KEY_CORE )
        return _( "Core" );

    if( aItem.GetTypeName() == KEY_PREPREG )
        return _( "PrePreg" );

    return wxGetTranslation( aItem.GetTypeName() );
}

} // namespace


double RelativeLuminance( const wxColour& aColor )
{
    return 0.2126 * linearized( aColor.Red() ) + 0.7152 * linearized( aColor.Green() )
           + 0.0722 * linearized( aColor.Blue() );
}


STACKUP_ROW_COLORS StackupRowColors( STACKUP_ROW_KIND aKind )
{
    // Relative luminance, brightest to darkest: silkscreen 0.90, dielectric 0.60, paste 0.39, copper 0.28,
    // mask 0.11. The dark row takes white text, the others black.
    switch( aKind )
    {
    case STACKUP_ROW_KIND::SILK: return { wxColour( 0xF4, 0xF4, 0xF0 ), wxColour( 0, 0, 0 ) };
    case STACKUP_ROW_KIND::DIELECTRIC: return { wxColour( 0xDC, 0xCB, 0x96 ), wxColour( 0, 0, 0 ) };
    case STACKUP_ROW_KIND::PASTE: return { wxColour( 0xA6, 0xA6, 0xB0 ), wxColour( 0, 0, 0 ) };
    case STACKUP_ROW_KIND::COPPER: return { wxColour( 0xC8, 0x80, 0x2A ), wxColour( 0, 0, 0 ) };
    case STACKUP_ROW_KIND::MASK: return { wxColour( 0x2F, 0x6B, 0x3F ), wxColour( 0xFF, 0xFF, 0xFF ) };
    }

    return { wxColour( 0xFF, 0xFF, 0xFF ), wxColour( 0, 0, 0 ) };
}


double CopperWeightOunces( int aThickness )
{
    return pcbIUScale.IUTomm( aThickness ) / OUNCE_COPPER_MM;
}


int CopperThicknessFromWeight( double aOunces )
{
    return pcbIUScale.mmToIU( aOunces * OUNCE_COPPER_MM );
}


STACKUP_MODEL::STACKUP_MODEL( const BOARD& aBoard ) :
        m_stackup( aBoard.GetStackupOrDefault() ),
        m_copperLayerCount( aBoard.GetCopperLayerCount() )
{
    // The names of the layers are the board's, as Board Setup shows them
    for( BOARD_STACKUP_ITEM* item : m_stackup.GetList() )
    {
        if( item->GetType() != BS_ITEM_TYPE_DIELECTRIC )
            item->SetLayerName( aBoard.GetLayerName( item->GetBrdLayerId() ) );
    }
}


STACKUP_MODEL::STACKUP_MODEL( const BOARD_STACKUP& aStackup, int aCopperLayerCount ) :
        m_stackup( aStackup ),
        m_copperLayerCount( aCopperLayerCount )
{
}


bool STACKUP_MODEL::operator==( const STACKUP_MODEL& aOther ) const
{
    return m_copperLayerCount == aOther.m_copperLayerCount && m_stackup == aOther.m_stackup;
}


STACKUP_STALENESS StackupStaleness( const STACKUP_MODEL& aStagedFrom, const STACKUP_MODEL& aBoardNow, bool aIsEdited )
{
    if( aStagedFrom == aBoardNow )
        return STACKUP_STALENESS::CURRENT;

    return aIsEdited ? STACKUP_STALENESS::CONFLICT : STACKUP_STALENESS::RELOAD;
}


wxString STACKUP_MODEL::RowName( const BOARD_STACKUP_ITEM& aItem, int aSublayer )
{
    if( aItem.GetType() != BS_ITEM_TYPE_DIELECTRIC )
        return aItem.GetLayerName();

    wxString name = aItem.FormatDielectricLayerName();

    if( aItem.GetSublayersCount() > 1 )
        name << wxString::Format( wxT( "  (%d/%d)" ), aSublayer + 1, aItem.GetSublayersCount() );

    return name;
}


std::vector<STACKUP_ROW> STACKUP_MODEL::Rows()
{
    std::vector<STACKUP_ROW> rows;

    for( BOARD_STACKUP_ITEM* item : m_stackup.GetList() )
    {
        if( !item->IsEnabled() )
            continue;

        for( int sublayer = 0; sublayer < item->GetSublayersCount(); ++sublayer )
        {
            STACKUP_ROW row;

            row.m_item = item;
            row.m_sublayer = sublayer;
            row.m_kind = kindOf( item->GetType() );
            row.m_number = static_cast<int>( rows.size() ) + 1;
            row.m_name = RowName( *item, sublayer );
            row.m_material = materialText( *item, sublayer );
            row.m_type = typeText( *item );

            // Only the first sublayer of a dielectric names its type, as in Board Setup
            if( sublayer > 0 )
                row.m_type = wxEmptyString;

            row.m_hasThickness = item->IsThicknessEditable();

            if( row.m_hasThickness )
                row.m_thickness = item->GetThickness( sublayer );

            if( row.m_kind == STACKUP_ROW_KIND::COPPER )
                row.m_weight = CopperWeightOunces( row.m_thickness );

            row.m_hasEpsilonR = item->HasEpsilonRValue();

            if( row.m_hasEpsilonR )
                row.m_epsilonR = item->GetEpsilonR( sublayer );

            row.m_hasLossTangent = item->HasLossTangentValue();

            if( row.m_hasLossTangent )
                row.m_lossTangent = item->GetLossTangent( sublayer );

            rows.push_back( row );
        }
    }

    return rows;
}


STACKUP_TOTALS STACKUP_MODEL::Totals()
{
    STACKUP_TOTALS totals;

    for( const STACKUP_ROW& row : Rows() )
    {
        totals.m_rows++;

        if( row.m_kind == STACKUP_ROW_KIND::COPPER )
            totals.m_copperLayers++;
    }

    totals.m_thickness = m_stackup.BuildBoardThicknessFromStackup();
    return totals;
}


STACKUP_SYMMETRY STACKUP_MODEL::Symmetry()
{
    // Silkscreen and paste do not take part: they sit outside the board and one side often has none
    std::vector<STACKUP_ROW> rows;

    for( const STACKUP_ROW& row : Rows() )
    {
        if( row.m_kind != STACKUP_ROW_KIND::SILK && row.m_kind != STACKUP_ROW_KIND::PASTE )
            rows.push_back( row );
    }

    STACKUP_SYMMETRY result;
    const int        count = static_cast<int>( rows.size() );
    constexpr double tolerance = 1e-9;

    for( int upper = 0; upper < count / 2; ++upper )
    {
        const STACKUP_ROW& first = rows[upper];
        const STACKUP_ROW& second = rows[count - 1 - upper];
        wxString           difference;

        if( first.m_kind != second.m_kind )
            difference = _( "layer kind" );
        else if( first.m_kind == STACKUP_ROW_KIND::DIELECTRIC
                 && first.m_item->GetTypeName() != second.m_item->GetTypeName() )
            difference = _( "type" );
        else if( first.m_material != second.m_material )
            difference = _( "material" );
        else if( first.m_thickness != second.m_thickness )
            difference = _( "thickness" );
        else if( std::abs( first.m_epsilonR - second.m_epsilonR ) > tolerance )
            difference = _( "Dk" );
        else if( std::abs( first.m_lossTangent - second.m_lossTangent ) > tolerance )
            difference = _( "Df" );

        if( !difference.IsEmpty() )
        {
            result.m_symmetric = false;
            result.m_firstRow = first.m_number;
            result.m_secondRow = second.m_number;
            result.m_difference = difference;
            return result;
        }
    }

    return result;
}


void STACKUP_MODEL::renumberDielectrics()
{
    int id = 0;

    for( BOARD_STACKUP_ITEM* item : m_stackup.GetList() )
    {
        if( item->GetType() == BS_ITEM_TYPE_DIELECTRIC )
            item->SetDielectricLayerId( ++id );
    }
}


bool STACKUP_MODEL::AddDielectricAfter( int aRowNumber )
{
    for( const STACKUP_ROW& row : Rows() )
    {
        if( row.m_number != aRowNumber )
            continue;

        if( row.m_kind != STACKUP_ROW_KIND::DIELECTRIC )
            return false;

        BOARD_STACKUP_ITEM& item = *row.m_item;
        const int           after = row.m_sublayer;

        item.AddDielectricPrms( after + 1 );
        item.SetThickness( item.GetThickness( after ), after + 1 );
        item.SetMaterial( item.GetMaterial( after ), after + 1 );
        item.SetEpsilonR( item.GetEpsilonR( after ), after + 1 );
        item.SetLossTangent( item.GetLossTangent( after ), after + 1 );
        item.SetSpecFreq( item.GetSpecFreq( after ), after + 1 );
        item.SetDielectricModel( item.GetDielectricModel( after ), after + 1 );
        item.SetColor( item.GetColor( after ), after + 1 );
        return true;
    }

    return false;
}


bool STACKUP_MODEL::CanRemoveDielectric( int aRowNumber )
{
    for( const STACKUP_ROW& row : Rows() )
    {
        if( row.m_number == aRowNumber )
            return row.m_kind == STACKUP_ROW_KIND::DIELECTRIC && row.m_item->GetSublayersCount() > 1;
    }

    return false;
}


bool STACKUP_MODEL::RemoveDielectric( int aRowNumber )
{
    if( !CanRemoveDielectric( aRowNumber ) )
        return false;

    for( const STACKUP_ROW& row : Rows() )
    {
        if( row.m_number == aRowNumber )
        {
            row.m_item->RemoveDielectricPrms( row.m_sublayer );
            return true;
        }
    }

    return false;
}


bool STACKUP_MODEL::CanAddCopperPair() const
{
    return m_copperLayerCount < 32;
}


bool STACKUP_MODEL::CanRemoveCopperPair() const
{
    return m_copperLayerCount >= 4;
}


std::vector<PCB_LAYER_ID> STACKUP_MODEL::LayersOfLastCopperPair() const
{
    std::vector<PCB_LAYER_ID> layers;

    if( m_copperLayerCount < 4 )
        return layers;

    layers.push_back( static_cast<PCB_LAYER_ID>( In1_Cu + 2 * ( m_copperLayerCount - 4 ) ) );
    layers.push_back( static_cast<PCB_LAYER_ID>( In1_Cu + 2 * ( m_copperLayerCount - 3 ) ) );
    return layers;
}


bool STACKUP_MODEL::AddCopperPair()
{
    if( !CanAddCopperPair() )
        return false;

    // The stackup owns its items and only appends, so the list is rebuilt from copies
    std::vector<BOARD_STACKUP_ITEM> items;

    for( const BOARD_STACKUP_ITEM* item : m_stackup.GetList() )
        items.emplace_back( *item );

    auto bottomCopper = std::ranges::find_if( items,
                                              []( const BOARD_STACKUP_ITEM& aItem )
                                              {
                                                  return aItem.GetBrdLayerId() == B_Cu;
                                              } );

    if( bottomCopper == items.end() || bottomCopper == items.begin() )
        return false;

    // The dielectric above the bottom copper is the template: the new ones take its values
    const BOARD_STACKUP_ITEM* source = nullptr;

    for( auto it = bottomCopper; it != items.begin(); )
    {
        --it;

        if( it->GetType() == BS_ITEM_TYPE_DIELECTRIC )
        {
            source = &*it;
            break;
        }
    }

    // ... In_k, D, [In_k+1, D, In_k+2, D], B_Cu
    std::vector<BOARD_STACKUP_ITEM> added;
    const int                       innerStart = m_copperLayerCount - 2;

    for( int pair = 0; pair < 2; ++pair )
    {
        BOARD_STACKUP_ITEM copper( BS_ITEM_TYPE_COPPER );

        copper.SetBrdLayerId( static_cast<PCB_LAYER_ID>( In1_Cu + 2 * ( innerStart + pair ) ) );
        copper.SetTypeName( KEY_COPPER );
        copper.SetLayerName( LSET::Name( copper.GetBrdLayerId() ) );
        copper.SetEnabled( true );
        added.push_back( copper );

        BOARD_STACKUP_ITEM dielectric( BS_ITEM_TYPE_DIELECTRIC );

        if( source )
            dielectric = *source;

        dielectric.SetEnabled( true );
        added.push_back( dielectric );
    }

    items.insert( items.begin() + ( bottomCopper - items.begin() ), added.begin(), added.end() );

    // Rebuild with the stackup-wide settings kept
    BOARD_STACKUP rebuilt = m_stackup;

    rebuilt.RemoveAll();

    for( const BOARD_STACKUP_ITEM& item : items )
        rebuilt.Add( new BOARD_STACKUP_ITEM( item ) );

    m_stackup = rebuilt;

    // Core and prepreg alternate down the stack, as in the default stackup
    int ordinal = 0;

    for( BOARD_STACKUP_ITEM* item : m_stackup.GetList() )
    {
        if( item->GetType() != BS_ITEM_TYPE_DIELECTRIC )
            continue;

        if( ordinal >= m_copperLayerCount - 1 )
            item->SetTypeName( ( ordinal & 1 ) == 0 ? KEY_CORE : KEY_PREPREG );

        ++ordinal;
    }

    renumberDielectrics();
    m_copperLayerCount += 2;
    return true;
}


bool STACKUP_MODEL::RemoveCopperPair()
{
    if( !CanRemoveCopperPair() )
        return false;

    const std::vector<PCB_LAYER_ID> layers = LayersOfLastCopperPair();

    std::vector<BOARD_STACKUP_ITEM> items;

    for( const BOARD_STACKUP_ITEM* item : m_stackup.GetList() )
        items.emplace_back( *item );

    std::erase_if( items,
                   [&]( const BOARD_STACKUP_ITEM& aItem )
                   {
                       return aItem.GetType() == BS_ITEM_TYPE_COPPER
                              && std::ranges::find( layers, aItem.GetBrdLayerId() ) != layers.end();
                   } );

    // The two dielectrics nearest the bottom copper go with them
    int toRemove = 2;

    for( int index = static_cast<int>( items.size() ) - 1; index >= 0 && toRemove > 0; --index )
    {
        if( items[index].GetType() == BS_ITEM_TYPE_DIELECTRIC )
        {
            items.erase( items.begin() + index );
            --toRemove;
        }
    }

    BOARD_STACKUP rebuilt = m_stackup;

    rebuilt.RemoveAll();

    for( const BOARD_STACKUP_ITEM& item : items )
        rebuilt.Add( new BOARD_STACKUP_ITEM( item ) );

    m_stackup = rebuilt;
    renumberDielectrics();
    m_copperLayerCount -= 2;
    return true;
}


bool STACKUP_MODEL::Validate( wxString* aMessage )
{
    wxString message;

    auto note = [&]( const wxString& aText )
    {
        if( !message.IsEmpty() )
            message << wxT( "\n" );

        message << aText;
    };

    bool badEpsilon = false;
    bool badLoss = false;
    bool badThickness = false;

    for( const STACKUP_ROW& row : Rows() )
    {
        badEpsilon |= row.m_hasEpsilonR && !IsValidStackupValue( STACKUP_VALUE::EPSILON_R, row.m_epsilonR );
        badLoss |= row.m_hasLossTangent && !IsValidStackupValue( STACKUP_VALUE::LOSS_TANGENT, row.m_lossTangent );
        badThickness |= row.m_hasThickness && !IsValidStackupValue( STACKUP_VALUE::THICKNESS, row.m_thickness );
    }

    // Board Setup's rule and texts (stackup_validation.h)
    if( badEpsilon )
        note( StackupValueError( STACKUP_VALUE::EPSILON_R ) );

    if( badLoss )
        note( StackupValueError( STACKUP_VALUE::LOSS_TANGENT ) );

    if( badThickness )
        note( StackupValueError( STACKUP_VALUE::THICKNESS ) );

    if( aMessage )
        *aMessage = message;

    return message.IsEmpty();
}


DIELECTRIC_SUBSTRATE_LIST STACKUP_MODEL::MaterialList( BOARD_STACKUP_ITEM_TYPE aType )
{
    DIELECTRIC_SUBSTRATE_LIST::DL_MATERIAL_LIST_TYPE listType = DIELECTRIC_SUBSTRATE_LIST::DL_MATERIAL_DIELECTRIC;

    if( aType == BS_ITEM_TYPE_SOLDERMASK )
        listType = DIELECTRIC_SUBSTRATE_LIST::DL_MATERIAL_SOLDERMASK;
    else if( aType == BS_ITEM_TYPE_SILKSCREEN )
        listType = DIELECTRIC_SUBSTRATE_LIST::DL_MATERIAL_SILKSCREEN;

    DIELECTRIC_SUBSTRATE_LIST list( listType );

    // Materials the stack already uses and the list lacks are added, as Board Setup does
    for( const BOARD_STACKUP_ITEM* item : m_stackup.GetList() )
    {
        if( item->GetType() != aType )
            continue;

        for( int sublayer = 0; sublayer < item->GetSublayersCount(); ++sublayer )
        {
            if( item->GetMaterial( sublayer ).IsEmpty() )
                continue;

            if( list.FindSubstrate( item->GetMaterial( sublayer ), item->GetEpsilonR( sublayer ),
                                    item->GetLossTangent( sublayer ) )
                < 0 )
            {
                DIELECTRIC_SUBSTRATE substrate;

                substrate.m_Name = item->GetMaterial( sublayer );
                substrate.m_EpsilonR = item->GetEpsilonR( sublayer );
                substrate.m_LossTangent = item->GetLossTangent( sublayer );
                list.AppendSubstrate( substrate );
            }
        }
    }

    return list;
}


void STACKUP_MODEL::ApplySubstrate( BOARD_STACKUP_ITEM& aItem, int aSublayer, const DIELECTRIC_SUBSTRATE& aSubstrate )
{
    aItem.SetMaterial( aSubstrate.m_Name, aSublayer );
    aItem.SetEpsilonR( aSubstrate.m_EpsilonR, aSublayer );
    aItem.SetLossTangent( aSubstrate.m_LossTangent, aSublayer );

    // A color the person chose stays; a standard one follows the material
    if( aItem.GetType() == BS_ITEM_TYPE_DIELECTRIC && !aItem.GetColor( aSublayer ).StartsWith( wxT( "#" ) ) )
        aItem.SetColor( DefaultDielectricColorName( aSubstrate.m_Name ), aSublayer );
}


bool CommitStackupToBoard( BOARD* aBoard, const BOARD_STACKUP& aStackup )
{
    BOARD_DESIGN_SETTINGS& settings = aBoard->GetDesignSettings();
    BOARD_STACKUP&         boardStackup = settings.GetStackupDescriptor();
    STRING_FORMATTER       oldStackup;

    // FormatBoardStackup() (using FormatInternalUnits()) expects a "C" locale to execute some tests
    LOCALE_IO dummy;
    boardStackup.FormatBoardStackup( &oldStackup, aBoard );

    // copy enabled items to the new board stackup
    boardStackup.RemoveAll();

    for( BOARD_STACKUP_ITEM* item : aStackup.GetList() )
    {
        if( item->IsEnabled() )
            boardStackup.Add( new BOARD_STACKUP_ITEM( *item ) );
    }

    STRING_FORMATTER newStackup;
    boardStackup.FormatBoardStackup( &newStackup, aBoard );

    bool modified = oldStackup.GetString() != newStackup.GetString();
    int  thickness = boardStackup.BuildBoardThicknessFromStackup();

    if( settings.GetBoardThickness() != thickness )
    {
        settings.SetBoardThickness( thickness );
        modified = true;
    }

    if( boardStackup.m_HasDielectricConstrains != aStackup.m_HasDielectricConstrains )
    {
        boardStackup.m_HasDielectricConstrains = aStackup.m_HasDielectricConstrains;
        modified = true;
    }

    if( !settings.m_HasStackup )
    {
        settings.m_HasStackup = true;
        modified = true;
    }

    if( modified )
    {
        // Backdrill stub length comes from layer distances, so a chart reporting stubs is
        // stale the moment the stackup changes
        aBoard->BumpDrillModelGeneration();
    }

    return modified;
}


bool SetBoardCopperLayerCount( BOARD* aBoard, int aCopperLayerCount )
{
    LSET previousEnabled = aBoard->GetEnabledLayers();
    LSET enabledLayers = previousEnabled;

    enabledLayers.ClearCopperLayers();
    enabledLayers |= LSET::AllCuMask( aCopperLayerCount );

    if( enabledLayers == previousEnabled )
        return false;

    // Layers that go have nothing left on them: items left on a removed copper layer are DRC errors and cruft in
    // the file, as Board Setup says too
    const LSET removed = previousEnabled & ~enabledLayers;

    for( PCB_LAYER_ID layer : removed )
        aBoard->RemoveAllItemsOnLayer( layer );

    aBoard->SetEnabledLayers( enabledLayers );

    // Ensure enabled layers are also visible, to avoid mistakes if some enabled layers are not visible
    const LSET changedLayers = enabledLayers ^ previousEnabled;

    aBoard->SetVisibleLayers( aBoard->GetVisibleLayers() | changedLayers );

    // Ensure items with through holes have all inner copper layers
    for( FOOTPRINT* footprint : aBoard->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            if( pad->HasHole() && pad->IsOnCopperLayer() )
                pad->SetLayerSet( pad->GetLayerSet() | LSET::InternalCuMask() );
        }
    }

    return true;
}

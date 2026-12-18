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
#include "pour_fill_properties.h"

#include <algorithm>
#include <memory>

#include <wx/intl.h>

#include <base_units.h>
#include <zone_pour_state.h>
#include <zone_settings.h>


DOCUMENT_PROPERTIES BuildPourFillProperties( const wxString& aGroup, const POUR_FILL_STORES& aStores )
{
    using ROW = DOCUMENT_PROPERTY;
    using POLYGON_POURS::POUR_FILL_STYLE;
    namespace KEYS = POUR_FILL_KEYS;

    DOCUMENT_PROPERTIES rows;
    ZONE_SETTINGS*      draft = aStores.draft;
    POUR_FILL_STORES    stores = aStores; // the closures outlive the caller's struct

    if( !draft )
        return rows;

    auto changed = [stores]()
    {
        if( stores.changed )
            stores.changed();
    };

    auto shownFor = []( ZONE_SETTINGS* aDraft, std::initializer_list<POUR_FILL_STYLE> aStyles )
    {
        std::vector<POUR_FILL_STYLE> styles( aStyles );

        return [aDraft, styles]()
        {
            return std::find( styles.begin(), styles.end(), POLYGON_POURS::FillStyleOf( *aDraft ) ) != styles.end();
        };
    };

    auto add = [&]( ROW aRow, std::function<bool()> aIsShown = {} )
    {
        aRow.isShown = std::move( aIsShown );
        rows.push_back( std::move( aRow ) );
    };

    auto lengthRow = [&]( const wxString& aKey, const wxString& aLabel, int ZONE_SETTINGS::* aMember )
    {
        return ROW::Length(
                aGroup, aKey, aLabel,
                [draft, aMember]() -> long long
                {
                    return draft->*aMember;
                },
                [draft, aMember, changed]( long long aValue )
                {
                    draft->*aMember = static_cast<int>( std::max( 0LL, aValue ) );
                    changed();
                } );
    };

    ROW fillStyle = ROW::Choice(
            aGroup, KEYS::FILL_STYLE, _( "Fill Style" ), POLYGON_POURS::FillStyleNames(),
            [draft]()
            {
                return static_cast<int>( POLYGON_POURS::FillStyleOf( *draft ) );
            },
            [draft, changed]( int aIndex )
            {
                if( aIndex < 0 || aIndex > static_cast<int>( POUR_FILL_STYLE::NONE ) )
                    return;

                POLYGON_POURS::SetFillStyle( *draft, static_cast<POUR_FILL_STYLE>( aIndex ) );
                changed();
            } );

    // Altium's three buttons, each showing its own fields beneath
    fillStyle.presentation = ROW::PRESENTATION::SEGMENTED;
    add( std::move( fillStyle ) );

    // Solid
    auto isSolid = shownFor( draft, { POUR_FILL_STYLE::SOLID } );

    add( ROW::Bool(
                 aGroup, KEYS::REMOVE_ISLANDS, _( "Remove Islands Less Than" ),
                 [draft]()
                 {
                     return POLYGON_POURS::IsRemovingSmallIslands( draft->GetIslandRemovalMode() );
                 },
                 [draft, changed]( bool aIsRemoving )
                 {
                     bool isRemovingDeadCopper = POLYGON_POURS::IsRemovingDeadCopper( draft->GetIslandRemovalMode() );
                     draft->SetIslandRemovalMode(
                             POLYGON_POURS::IslandRemovalFor( isRemovingDeadCopper, aIsRemoving ) );
                     changed();
                 } ),
         isSolid );

    ROW area;
    area.kind = ROW::KIND::TEXT;
    area.group = aGroup;
    area.key = KEYS::ISLAND_AREA;
    area.label = _( "Island Area" );
    area.getText = [draft, stores]() -> wxString
    {
        return stores.formatArea ? stores.formatArea( draft->GetMinIslandArea() ) : wxString();
    };
    area.setText = [draft, stores, changed]( const wxString& aText )
    {
        if( !stores.parseArea )
            return;

        draft->SetMinIslandArea( std::max( 0LL, stores.parseArea( aText ) ) );
        changed();
    };
    add( std::move( area ), isSolid );

    add( ROW::Info( aGroup, KEYS::ARC_APPROXIMATION, _( "Arc Approximation" ),
                    [stores]() -> wxString
                    {
                        return stores.arcApproximation ? stores.arcApproximation() : wxString();
                    } ),
         isSolid );

    // Remove Necks Less Than is KiCad's minimum width, always on: unticked is the smallest the filler accepts, and the
    // width ticked last is kept for ticking it again (Altium's starts at 5 mils)
    auto neckWidth = std::make_shared<int>( POLYGON_POURS::IsRemovingNecks( draft->m_ZoneMinThickness )
                                                    ? draft->m_ZoneMinThickness
                                                    : pcbIUScale.MilsToIU( 5 ) );

    add( ROW::Bool(
                 aGroup, KEYS::REMOVE_NECKS, _( "Remove Necks Less Than" ),
                 [draft]()
                 {
                     return POLYGON_POURS::IsRemovingNecks( draft->m_ZoneMinThickness );
                 },
                 [draft, neckWidth, changed]( bool aIsRemoving )
                 {
                     draft->m_ZoneMinThickness = POLYGON_POURS::MinimumWidthFor( aIsRemoving, *neckWidth );
                     changed();
                 } ),
         isSolid );

    add( ROW::Length(
                 aGroup, KEYS::NECK_WIDTH, _( "Neck Width" ),
                 [draft, neckWidth]() -> long long
                 {
                     return POLYGON_POURS::IsRemovingNecks( draft->m_ZoneMinThickness ) ? draft->m_ZoneMinThickness
                                                                                        : *neckWidth;
                 },
                 [draft, neckWidth, changed]( long long aWidth )
                 {
                     *neckWidth = static_cast<int>( std::max( 0LL, aWidth ) );

                     if( POLYGON_POURS::IsRemovingNecks( draft->m_ZoneMinThickness ) )
                         draft->m_ZoneMinThickness = POLYGON_POURS::MinimumWidthFor( true, *neckWidth );

                     changed();
                 } ),
         isSolid );

    // Hatched, and None, which shares its pad surround and minimum primitive
    auto isHatched = shownFor( draft, { POUR_FILL_STYLE::HATCHED } );
    auto isHatchedOrNone = shownFor( draft, { POUR_FILL_STYLE::HATCHED, POUR_FILL_STYLE::NONE } );

    add( ROW::Length(
                 aGroup, KEYS::HATCH_WIDTH, _( "Track Width" ),
                 [draft]() -> long long
                 {
                     return draft->m_HatchThickness;
                 },
                 [draft, changed]( long long aWidth )
                 {
                     POLYGON_POURS::SetHatchTrackWidth( *draft, static_cast<int>( aWidth ) );
                     changed();
                 } ),
         isHatched );

    // None's Track Width is the hatch's, unused: a pour with no fill has only its outline
    add( ROW::Info( aGroup, KEYS::OUTLINE_WIDTH, _( "Track Width" ),
                    [draft, stores]() -> wxString
                    {
                        wxString width =
                                stores.formatLength ? stores.formatLength( draft->m_HatchThickness ) : wxString();
                        return wxString::Format( _( "%s (not used: an outline only)" ), width );
                    } ),
         shownFor( draft, { POUR_FILL_STYLE::NONE } ) );

    add( ROW::Length(
                 aGroup, KEYS::HATCH_GRID, _( "Grid Size" ),
                 [draft]() -> long long
                 {
                     return POLYGON_POURS::HatchGridSize( *draft );
                 },
                 [draft, changed]( long long aGridSize )
                 {
                     POLYGON_POURS::SetHatchGridSize( *draft, static_cast<int>( aGridSize ) );
                     changed();
                 } ),
         isHatched );

    wxArrayString surrounds;
    surrounds.Add( _( "Arcs" ) );
    surrounds.Add( _( "Octagons" ) );

    add( ROW::Choice(
                 aGroup, KEYS::PAD_SURROUND, _( "Surround Pad With" ), surrounds,
                 [draft]()
                 {
                     return draft->m_isSurroundingPadsWithOctagons ? 1 : 0;
                 },
                 [draft, changed]( int aIndex )
                 {
                     draft->m_isSurroundingPadsWithOctagons = aIndex == 1;
                     changed();
                 } ),
         isHatchedOrNone );

    ROW hatchMode = ROW::Choice(
            aGroup, KEYS::HATCH_MODE, _( "Hatch Mode" ), POLYGON_POURS::HatchModeNames(),
            [draft]()
            {
                std::optional<POLYGON_POURS::HATCH_MODE> mode =
                        POLYGON_POURS::HatchModeFor( draft->m_hatchFillLines, draft->m_HatchOrientation );
                return mode ? static_cast<int>( *mode ) : 0;
            },
            [draft, changed]( int aIndex )
            {
                if( aIndex < 0 || aIndex > static_cast<int>( POLYGON_POURS::HATCH_MODE::VERTICAL ) )
                    return;

                POLYGON_POURS::ApplyHatchMode( static_cast<POLYGON_POURS::HATCH_MODE>( aIndex ),
                                               draft->m_hatchFillLines, draft->m_HatchOrientation );
                changed();
            } );

    // Altium's four buttons, named short in a pane too narrow for the names
    hatchMode.presentation = ROW::PRESENTATION::SEGMENTED;
    hatchMode.shortChoices = POLYGON_POURS::HatchModeShortNames();
    add( std::move( hatchMode ), isHatched );

    add( lengthRow( KEYS::MIN_PRIMITIVE, _( "Min Prim Length" ), &ZONE_SETTINGS::m_minPrimitiveLength ),
         isHatchedOrNone );

    // Every style
    wxArrayString pourOvers;
    pourOvers.Add( _( "Pour Over All Same Net Objects" ) );
    pourOvers.Add( _( "Pour Over Same Net Polygons Only" ) );
    pourOvers.Add( _( "Don't Pour Over Same Net Objects" ) );

    ROW pourOver = ROW::Choice(
            aGroup, KEYS::POUR_OVER, _( "Pour Over" ), pourOvers,
            [draft]()
            {
                return static_cast<int>( draft->GetPourOver() );
            },
            [draft, changed]( int aIndex )
            {
                if( aIndex < 0 || aIndex > static_cast<int>( POUR_OVER::NO_SAME_NET_OBJECTS ) )
                    return;

                draft->SetPourOver( static_cast<POUR_OVER>( aIndex ) );
                changed();
            } );

    // Across the whole row, so the longest choice shows whole, as Altium's drop-down does
    pourOver.presentation = ROW::PRESENTATION::WIDE_LIST;
    add( std::move( pourOver ) );

    add( ROW::Bool(
            aGroup, KEYS::DEAD_COPPER, _( "Remove Dead Copper" ),
            [draft]()
            {
                return POLYGON_POURS::IsRemovingDeadCopper( draft->GetIslandRemovalMode() );
            },
            [draft, changed]( bool aIsRemoving )
            {
                bool isRemovingIslands = POLYGON_POURS::IsRemovingSmallIslands( draft->GetIslandRemovalMode() );
                draft->SetIslandRemovalMode( POLYGON_POURS::IslandRemovalFor( aIsRemoving, isRemovingIslands ) );
                changed();
            } ) );

    // Short enough for the value column at the pane's default width; the tooltip says what is to come
    ROW voidRotation = ROW::Info( aGroup, KEYS::VOID_ROTATION, _( "Optimal Void Rotation" ),
                                  []() -> wxString
                                  {
                                      return _( "Not built" );
                                  } );
    voidRotation.toolTip = _( "Not built yet: Optimal Void Rotation comes with #704" );
    add( std::move( voidRotation ) );

    return rows;
}


std::vector<std::vector<wxString>> PourOutlineVertexRows( const std::vector<VECTOR2I>& aCorners,
                                                          const POUR_OUTLINE_FORMATS&  aFormats )
{
    std::vector<std::vector<wxString>> rows;

    for( size_t ii = 0; ii < aCorners.size(); ++ii )
    {
        const VECTOR2I& corner = aCorners[ii];

        // Placement makes straight corners only, so every corner's arc angle is 0
        rows.push_back( { wxString::Format( wxS( "%zu" ), ii + 1 ), aFormats.x ? aFormats.x( corner.x ) : wxString(),
                          aFormats.y ? aFormats.y( corner.y ) : wxString(),
                          aFormats.angle ? aFormats.angle( 0.0 ) : wxString() } );
    }

    return rows;
}


DOCUMENT_TABLE BuildPourOutlineTable( std::function<std::vector<VECTOR2I>()> aCorners, POUR_OUTLINE_FORMATS aFormats )
{
    DOCUMENT_TABLE table;
    table.title = _( "Outline Vertices" );
    table.key = POUR_FILL_KEYS::OUTLINE_VERTICES;
    table.columns = { _( "Index" ), _( "X" ), _( "Y" ), _( "Arc Angle" ) };
    table.getRows = [corners = std::move( aCorners ), formats = std::move( aFormats )]()
    {
        return PourOutlineVertexRows( corners ? corners() : std::vector<VECTOR2I>(), formats );
    };

    return table;
}

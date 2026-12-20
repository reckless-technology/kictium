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

#include "zone_pour_state.h"

#include <algorithm>
#include <cmath>
#include <set>

#include <board.h>
#include <base_units.h>
#include <geometry/shape_poly_set.h>
#include <pcb_marker.h>
#include <zone.h>
#include <zones.h>
#include <zone_settings.h>
#include <wx/intl.h>


namespace POLYGON_POURS
{

bool IsPour( const ZONE& aZone )
{
    return !aZone.GetIsRuleArea() && !aZone.IsTeardropArea() && !aZone.GetParentFootprint() && aZone.IsOnCopperLayer();
}


bool IsModified( const ZONE& aZone )
{
    // An outline-only pour is never filled, so it is never waiting to be
    return IsPour( aZone ) && !aZone.IsShelved() && !aZone.IsOutlineOnly()
           && ( aZone.NeedRefill() || !aZone.IsFilled() );
}


bool IsPourCutout( const ZONE& aZone )
{
    return aZone.GetIsRuleArea() && !aZone.GetParentFootprint() && aZone.GetDoNotAllowZoneFills()
           && !aZone.GetDoNotAllowTracks() && !aZone.GetDoNotAllowVias() && !aZone.GetDoNotAllowPads()
           && !aZone.GetDoNotAllowFootprints() && !aZone.GetPlacementAreaEnabled();
}


int PourCutoutDashWidth()
{
    return pcbIUScale.mmToIU( 0.15 );
}


POUR_FILL_STYLE FillStyleOf( const ZONE& aZone )
{
    if( aZone.IsOutlineOnly() )
        return POUR_FILL_STYLE::NONE;

    return aZone.GetFillMode() == ZONE_FILL_MODE::HATCH_PATTERN ? POUR_FILL_STYLE::HATCHED : POUR_FILL_STYLE::SOLID;
}


POUR_FILL_STYLE FillStyleOf( const ZONE_SETTINGS& aSettings )
{
    if( aSettings.m_isOutlineOnly )
        return POUR_FILL_STYLE::NONE;

    return aSettings.m_FillMode == ZONE_FILL_MODE::HATCH_PATTERN ? POUR_FILL_STYLE::HATCHED : POUR_FILL_STYLE::SOLID;
}


void SetFillStyle( ZONE& aZone, POUR_FILL_STYLE aStyle )
{
    if( FillStyleOf( aZone ) == aStyle )
        return;

    aZone.SetOutlineOnly( aStyle == POUR_FILL_STYLE::NONE );

    // An outline-only pour is never filled, so it is never waiting to be
    if( aStyle != POUR_FILL_STYLE::NONE )
    {
        aZone.SetFillMode( aStyle == POUR_FILL_STYLE::HATCHED ? ZONE_FILL_MODE::HATCH_PATTERN
                                                              : ZONE_FILL_MODE::POLYGONS );
        aZone.SetNeedRefill( true );
    }
}


void SetFillStyle( ZONE_SETTINGS& aSettings, POUR_FILL_STYLE aStyle )
{
    aSettings.m_isOutlineOnly = aStyle == POUR_FILL_STYLE::NONE;

    if( aStyle != POUR_FILL_STYLE::NONE )
    {
        aSettings.m_FillMode =
                aStyle == POUR_FILL_STYLE::HATCHED ? ZONE_FILL_MODE::HATCH_PATTERN : ZONE_FILL_MODE::POLYGONS;
    }
}


wxArrayString FillStyleNames()
{
    wxArrayString names;

    names.Add( _( "Solid" ) );
    names.Add( _( "Hatched" ) );
    names.Add( _( "None" ) );
    return names;
}


int HatchGridSize( const ZONE_SETTINGS& aSettings )
{
    return aSettings.m_HatchThickness + aSettings.m_HatchGap;
}


void SetHatchGridSize( ZONE_SETTINGS& aSettings, int aGridSize )
{
    aSettings.m_HatchGap = std::max( 0, aGridSize - aSettings.m_HatchThickness );
}


void SetHatchTrackWidth( ZONE_SETTINGS& aSettings, int aWidth )
{
    int gridSize = HatchGridSize( aSettings );
    aSettings.m_HatchThickness = std::max( 0, aWidth );
    SetHatchGridSize( aSettings, gridSize );
}


wxArrayString HatchModeNames()
{
    wxArrayString names;
    names.Add( _( "90 Degree" ) );
    names.Add( _( "45 Degree" ) );
    names.Add( _( "Horizontal" ) );
    names.Add( _( "Vertical" ) );
    return names;
}


wxArrayString HatchModeShortNames()
{
    wxArrayString names;
    names.Add( _( "90°" ) );
    names.Add( _( "45°" ) );
    names.Add( _( "Horiz." ) );
    names.Add( _( "Vert." ) );
    return names;
}


void CopyPourFill( const ZONE_SETTINGS& aFrom, ZONE_SETTINGS& aTo )
{
    aTo.m_isOutlineOnly = aFrom.m_isOutlineOnly;
    aTo.m_FillMode = aFrom.m_FillMode;
    aTo.m_ZoneMinThickness = aFrom.m_ZoneMinThickness;
    aTo.m_HatchThickness = aFrom.m_HatchThickness;
    aTo.m_HatchGap = aFrom.m_HatchGap;
    aTo.m_HatchOrientation = aFrom.m_HatchOrientation;
    aTo.m_hatchFillLines = aFrom.m_hatchFillLines;
    aTo.m_isSurroundingPadsWithOctagons = aFrom.m_isSurroundingPadsWithOctagons;
    aTo.m_minPrimitiveLength = aFrom.m_minPrimitiveLength;
    aTo.SetIslandRemovalMode( aFrom.GetIslandRemovalMode() );
    aTo.SetMinIslandArea( aFrom.GetMinIslandArea() );
    aTo.SetPourOver( aFrom.GetPourOver() );
}


void CopyPourFill( const ZONE_SETTINGS& aFrom, ZONE& aZone )
{
    aZone.SetOutlineOnly( aFrom.m_isOutlineOnly );
    aZone.SetFillMode( aFrom.m_FillMode );
    aZone.SetMinThickness( aFrom.m_ZoneMinThickness );
    aZone.SetHatchThickness( aFrom.m_HatchThickness );
    aZone.SetHatchGap( aFrom.m_HatchGap );
    aZone.SetHatchOrientation( aFrom.m_HatchOrientation );
    aZone.SetHatchFillLines( aFrom.m_hatchFillLines );
    aZone.SetSurroundingPadsWithOctagons( aFrom.m_isSurroundingPadsWithOctagons );
    aZone.SetMinPrimitiveLength( aFrom.m_minPrimitiveLength );
    aZone.SetIslandRemovalMode( aFrom.GetIslandRemovalMode() );
    aZone.SetMinIslandArea( aFrom.GetMinIslandArea() );
    aZone.SetPourOver( aFrom.GetPourOver() );

    // An outline-only pour is never filled, so it is never waiting to be
    if( !aFrom.m_isOutlineOnly )
        aZone.SetNeedRefill( true );
}


void MakePourCutoutSettings( ZONE_SETTINGS& aSettings, PCB_LAYER_ID aLayer )
{
    aSettings.SetIsRuleArea( true );
    aSettings.m_Layers.reset().set( aLayer );
    aSettings.m_LayerProperties.clear();
    aSettings.m_Netcode = -1;
    aSettings.SetDoNotAllowZoneFills( true );
    aSettings.SetDoNotAllowTracks( false );
    aSettings.SetDoNotAllowVias( false );
    aSettings.SetDoNotAllowPads( false );
    aSettings.SetDoNotAllowFootprints( false );
    aSettings.SetPlacementAreaEnabled( false );
    aSettings.m_ZoneBorderDisplayStyle = ZONE_BORDER_DISPLAY_STYLE::NO_HATCH;
}


std::vector<ZONE*> ModifiedPours( const BOARD& aBoard )
{
    std::vector<ZONE*> pours;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsModified( *zone ) )
            pours.push_back( zone );
    }

    return pours;
}


std::vector<ZONE*> ShelvablePours( const BOARD& aBoard )
{
    std::vector<ZONE*> pours;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsPour( *zone ) && !zone->IsShelved() )
            pours.push_back( zone );
    }

    return pours;
}


std::vector<ZONE*> ShelvedPours( const BOARD& aBoard )
{
    std::vector<ZONE*> pours;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsPour( *zone ) && zone->IsShelved() )
            pours.push_back( zone );
    }

    return pours;
}


/// The ids the DRC markers of \a aBoard name, the waived markers aside.
static std::set<KIID> idsNamedByMarkers( const BOARD& aBoard )
{
    std::set<KIID> named;

    for( const PCB_MARKER* marker : aBoard.Markers() )
    {
        if( marker->GetMarkerType() != MARKER_BASE::MARKER_DRC || marker->IsExcluded() || !marker->GetRCItem() )
            continue;

        for( const KIID& id : marker->GetRCItem()->GetIDs() )
            named.insert( id );
    }

    return named;
}


std::vector<ZONE*> ViolatingPours( const BOARD& aBoard )
{
    const std::set<KIID> violating = idsNamedByMarkers( aBoard );
    std::vector<ZONE*>   pours;

    if( violating.empty() )
        return pours;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsPour( *zone ) && !zone->IsShelved() && violating.contains( zone->m_Uuid ) )
            pours.push_back( zone );
    }

    return pours;
}


COUNTS Count( const BOARD& aBoard, const std::vector<ZONE*>* aSelected )
{
    COUNTS counts;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( !IsPour( *zone ) )
            continue;

        ++counts.m_all;

        if( zone->IsShelved() )
            ++counts.m_shelved;
        else
            ++counts.m_shelvable;

        if( IsModified( *zone ) )
            ++counts.m_modified;
    }

    counts.m_violating = static_cast<int>( ViolatingPours( aBoard ).size() );

    if( aSelected )
    {
        for( ZONE* zone : *aSelected )
        {
            if( IsPour( *zone ) && !zone->IsShelved() )
                ++counts.m_selected;
        }
    }

    return counts;
}


void Shelve( ZONE& aZone )
{
    aZone.UnFill();
    aZone.SetShelved( true );
}


void Restore( ZONE& aZone )
{
    aZone.SetShelved( false );
    aZone.UnFill();
    aZone.SetNeedRefill( true );
}


wxString RepourAllCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "Repour &All %d Polygon(s)" ), aCounts.m_shelvable );
}


wxString RepourSelectedCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "&Repour Selected %d Polygon(s)" ), aCounts.m_selected );
}


wxString RepourModifiedCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "Repour M&odified %d Polygon(s)" ), aCounts.m_modified );
}


wxString RepourViolatingCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "Repour &Violating %d Polygon(s)" ), aCounts.m_violating );
}


wxString ShelveCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "S&helve %d Polygon(s)" ), aCounts.m_shelvable );
}


wxString RestoreCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "R&estore %d Shelved Polygon(s)" ), aCounts.m_shelved );
}


wxString RepouringStatusText()
{
    return _( "Repouring all polygons..." );
}


std::vector<OUTLINE_VERTEX> OutlineVertices( const ZONE& aZone )
{
    std::vector<OUTLINE_VERTEX> vertices;
    const SHAPE_POLY_SET*       outlines = aZone.Outline();

    for( int outline = 0; outline < outlines->OutlineCount(); ++outline )
    {
        for( int hole = -1; hole < outlines->HoleCount( outline ); ++hole )
        {
            const SHAPE_LINE_CHAIN& chain = hole < 0 ? outlines->COutline( outline ) : outlines->CHole( outline, hole );

            for( int index = 0; index < chain.PointCount(); ++index )
                vertices.push_back( { outline, hole, index, chain.CPoint( index ) } );
        }
    }

    return vertices;
}


namespace
{
    /// The outline or hole a row of the table is a corner of
    SHAPE_LINE_CHAIN& contourOf( ZONE& aZone, const OUTLINE_VERTEX& aVertex )
    {
        SHAPE_POLY_SET* outlines = aZone.Outline();

        return aVertex.m_hole < 0 ? outlines->Outline( aVertex.m_outline )
                                  : outlines->Hole( aVertex.m_outline, aVertex.m_hole );
    }


    /// A changed outline has its hatching redrawn and its pour marked modified
    void outlineChanged( ZONE& aZone )
    {
        aZone.HatchBorder();
        aZone.SetNeedRefill( true );
    }
} // namespace


bool MoveOutlineVertex( ZONE& aZone, size_t aRow, const VECTOR2I& aPosition )
{
    const std::vector<OUTLINE_VERTEX> vertices = OutlineVertices( aZone );

    if( aRow >= vertices.size() )
        return false;

    contourOf( aZone, vertices[aRow] ).SetPoint( vertices[aRow].m_index, aPosition );
    outlineChanged( aZone );
    return true;
}


bool InsertOutlineVertex( ZONE& aZone, size_t aRow )
{
    const std::vector<OUTLINE_VERTEX> vertices = OutlineVertices( aZone );

    if( aRow >= vertices.size() )
        return false;

    SHAPE_LINE_CHAIN& chain = contourOf( aZone, vertices[aRow] );
    const int         index = vertices[aRow].m_index;
    const VECTOR2I    next = chain.CPoint( ( index + 1 ) % chain.PointCount() );

    chain.Insert( index + 1, ( chain.CPoint( index ) + next ) / 2 );
    outlineChanged( aZone );
    return true;
}


bool RemoveOutlineVertex( ZONE& aZone, size_t aRow )
{
    const std::vector<OUTLINE_VERTEX> vertices = OutlineVertices( aZone );

    if( aRow >= vertices.size() )
        return false;

    SHAPE_LINE_CHAIN& chain = contourOf( aZone, vertices[aRow] );

    if( chain.PointCount() <= 3 )
        return false;

    chain.Remove( vertices[aRow].m_index );
    outlineChanged( aZone );
    return true;
}


ISLAND_REMOVAL_MODE IslandRemovalFor( bool aIsRemovingDeadCopper, bool aIsRemovingSmallIslands )
{
    if( aIsRemovingDeadCopper )
        return ISLAND_REMOVAL_MODE::ALWAYS;

    return aIsRemovingSmallIslands ? ISLAND_REMOVAL_MODE::AREA : ISLAND_REMOVAL_MODE::NEVER;
}


bool IsRemovingDeadCopper( ISLAND_REMOVAL_MODE aMode )
{
    return aMode == ISLAND_REMOVAL_MODE::ALWAYS;
}


bool IsRemovingSmallIslands( ISLAND_REMOVAL_MODE aMode )
{
    return aMode == ISLAND_REMOVAL_MODE::AREA;
}


int MinimumWidthFor( bool aIsRemovingNecks, int aNeckWidth )
{
    const int smallest = pcbIUScale.mmToIU( ZONE_THICKNESS_MIN_VALUE_MM );

    return aIsRemovingNecks ? std::max( aNeckWidth, smallest ) : smallest;
}


bool IsRemovingNecks( int aMinimumWidth )
{
    return aMinimumWidth > pcbIUScale.mmToIU( ZONE_THICKNESS_MIN_VALUE_MM );
}


bool IsChangedBy( const ZONE& aZone, POUR_CHANGE aChange )
{
    if( !IsPour( aZone ) )
        return false;

    switch( aChange )
    {
    case POUR_CHANGE::SHELVE: return !aZone.IsShelved();
    case POUR_CHANGE::UNSHELVE: return aZone.IsShelved();
    case POUR_CHANGE::LOCK: return !aZone.IsLocked();
    case POUR_CHANGE::UNLOCK: return aZone.IsLocked();
    case POUR_CHANGE::IGNORE_VIOLATIONS: return !aZone.IsIgnoringOnlineDrc();
    case POUR_CHANGE::KEEP_VIOLATIONS: return aZone.IsIgnoringOnlineDrc();
    }

    return false;
}


std::vector<ZONE*> Change( const std::vector<ZONE*>& aZones, POUR_CHANGE aChange )
{
    std::vector<ZONE*> changed;

    for( ZONE* zone : aZones )
    {
        if( !zone || !IsChangedBy( *zone, aChange ) )
            continue;

        switch( aChange )
        {
        case POUR_CHANGE::SHELVE: Shelve( *zone ); break;
        case POUR_CHANGE::UNSHELVE: Restore( *zone ); break;
        case POUR_CHANGE::LOCK: zone->SetLocked( true ); break;
        case POUR_CHANGE::UNLOCK: zone->SetLocked( false ); break;
        case POUR_CHANGE::IGNORE_VIOLATIONS: zone->SetIgnoringOnlineDrc( true ); break;
        case POUR_CHANGE::KEEP_VIOLATIONS: zone->SetIgnoringOnlineDrc( false ); break;
        }

        changed.push_back( zone );
    }

    return changed;
}


std::vector<ZONE*> PoursToRepour( const BOARD& aBoard, const std::vector<ZONE*>& aZones, const ZONE* aSelected,
                                  REPOUR_SCOPE aScope )
{
    // The ids the board's DRC markers name, the waived ones aside
    std::set<KIID> violating;

    if( aScope == REPOUR_SCOPE::VIOLATING_POURS )
        violating = idsNamedByMarkers( aBoard );

    std::vector<ZONE*> pours;

    for( ZONE* zone : aZones )
    {
        if( !zone || !IsPour( *zone ) || zone->IsShelved() )
            continue;

        bool isRepoured = false;

        switch( aScope )
        {
        case REPOUR_SCOPE::MODIFIED_POURS: isRepoured = IsModified( *zone ); break;
        case REPOUR_SCOPE::SELECTED_POURS: isRepoured = zone == aSelected; break;
        case REPOUR_SCOPE::VIOLATING_POURS: isRepoured = violating.contains( zone->m_Uuid ); break;
        case REPOUR_SCOPE::ALL_POURS: isRepoured = true; break;
        }

        if( isRepoured )
            pours.push_back( zone );
    }

    return pours;
}


std::vector<ZONE*> PoursToRepourAfterEdit( bool aIsRepouringModified, bool aIsRepouringDependent,
                                           const std::vector<ZONE*>& aModifiedPours,
                                           const std::vector<ZONE*>& aDamagedPours )
{
    std::vector<ZONE*> pours;

    // Pours are told apart by their UUID, not their address: a commit damages the before-image of a pour it modifies
    // too, a copy that shares the pour's UUID and is not the pour (#882)
    std::set<KIID> seen;

    auto add = [&]( ZONE* aZone )
    {
        if( aZone && IsPour( *aZone ) && !aZone->IsShelved() && !aZone->IsOutlineOnly()
            && seen.insert( aZone->m_Uuid ).second )
        {
            pours.push_back( aZone );
        }
    };

    if( aIsRepouringModified )
    {
        for( ZONE* zone : aModifiedPours )
            add( zone );
    }

    if( aIsRepouringDependent )
    {
        std::set<KIID> modified;

        for( ZONE* zone : aModifiedPours )
        {
            if( zone )
                modified.insert( zone->m_Uuid );
        }

        for( ZONE* zone : aDamagedPours )
        {
            if( zone && !modified.contains( zone->m_Uuid ) )
                add( zone );
        }
    }

    return pours;
}


std::vector<ZONE*> PoursToRefillAfterCommit( const REPOUR_POLICY& aPolicy, const std::vector<ZONE*>& aModifiedPours,
                                             const std::vector<ZONE*>& aDamagedPours )
{
    if( aPolicy.isAutoRefilling )
        return aDamagedPours;

    return PoursToRepourAfterEdit( aPolicy.isRepouringModified, aPolicy.isRepouringDependent, aModifiedPours,
                                   aDamagedPours );
}


wxString RepourScopeCaption( REPOUR_SCOPE aScope, int aCount )
{
    switch( aScope )
    {
    case REPOUR_SCOPE::MODIFIED_POURS: return wxString::Format( _( "&Modified Polygons (%d)" ), aCount );
    case REPOUR_SCOPE::SELECTED_POURS: return wxString::Format( _( "&Selected Polygons (%d)" ), aCount );
    case REPOUR_SCOPE::VIOLATING_POURS: return wxString::Format( _( "&Violating Polygons (%d)" ), aCount );
    case REPOUR_SCOPE::ALL_POURS: return _( "&Force Repour All Polygons" );
    }

    return wxEmptyString;
}


std::optional<HATCH_MODE> HatchModeFor( HATCH_FILL_LINES aLines, const EDA_ANGLE& aOrientation )
{
    switch( aLines )
    {
    case HATCH_FILL_LINES::HORIZONTAL: return HATCH_MODE::HORIZONTAL;
    case HATCH_FILL_LINES::VERTICAL: return HATCH_MODE::VERTICAL;
    case HATCH_FILL_LINES::GRID: break;
    }

    // A grid turned by 90 degrees is the same grid
    double degrees = std::fmod( aOrientation.AsDegrees(), 90.0 );

    if( degrees < 0.0 )
        degrees += 90.0;

    const double tolerance = 1e-6;

    if( degrees < tolerance || degrees > 90.0 - tolerance )
        return HATCH_MODE::DEGREES_90;

    if( std::abs( degrees - 45.0 ) < tolerance )
        return HATCH_MODE::DEGREES_45;

    return std::nullopt;
}


void ApplyHatchMode( HATCH_MODE aMode, HATCH_FILL_LINES& aLines, EDA_ANGLE& aOrientation )
{
    switch( aMode )
    {
    case HATCH_MODE::DEGREES_90:
        aLines = HATCH_FILL_LINES::GRID;
        aOrientation = ANGLE_0;
        break;

    case HATCH_MODE::DEGREES_45:
        aLines = HATCH_FILL_LINES::GRID;
        aOrientation = ANGLE_45;
        break;

    case HATCH_MODE::HORIZONTAL: aLines = HATCH_FILL_LINES::HORIZONTAL; break;
    case HATCH_MODE::VERTICAL: aLines = HATCH_FILL_LINES::VERTICAL; break;
    }
}


void ApplyShelvedIds( BOARD& aBoard, const std::vector<wxString>& aIds )
{
    std::set<wxString> shelved( aIds.begin(), aIds.end() );

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsPour( *zone ) && shelved.count( zone->m_Uuid.AsString() ) > 0 )
            Shelve( *zone );
    }
}


bool MigrateShelvedIds( BOARD& aBoard, const std::vector<wxString>& aIds )
{
    if( aIds.empty() || !ShelvedPours( aBoard ).empty() )
        return false;

    ApplyShelvedIds( aBoard, aIds );

    return !ShelvedPours( aBoard ).empty();
}


void UnfillShelved( BOARD& aBoard )
{
    for( ZONE* zone : aBoard.Zones() )
    {
        // Another program may have refilled a shelved or outline-only pour; the fill is not kept
        if( IsPour( *zone ) && ( zone->IsShelved() || zone->IsOutlineOnly() ) && zone->IsFilled() )
        {
            zone->UnFill();
            zone->SetNeedRefill( false );
        }
    }
}

} // namespace POLYGON_POURS

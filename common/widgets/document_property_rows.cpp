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
#include <widgets/document_property_rows.h>

#include <dialogs/panel_snapping.h>
#include <settings/snap_settings.h>


void AddSnapToGridRow( DOCUMENT_PROPERTIES& aRows, KIGFX::GRID_SNAPPING* aGridSnapping )
{
    aRows.push_back( DOCUMENT_PROPERTY::Choice(
            DOCUMENT_ROW_GROUPS::SNAP, DOCUMENT_ROW_KEYS::SNAP_GRID, _( "Snap to grid" ), GridSnapLabels(),
            [aGridSnapping]()
            {
                return static_cast<int>( *aGridSnapping );
            },
            [aGridSnapping]( int aIndex )
            {
                if( aIndex >= 0 && aIndex <= static_cast<int>( KIGFX::GRID_SNAPPING::NEVER ) )
                    *aGridSnapping = static_cast<KIGFX::GRID_SNAPPING>( aIndex );
            } ) );
}


void AddSnapInferenceRows( DOCUMENT_PROPERTIES& aRows, SNAP_INFERENCE_SETTINGS* aInference )
{
    struct INFERENCE_ROW
    {
        const wxString& key;
        wxString        label;
        bool SNAP_INFERENCE_SETTINGS::* member;
    };

    const INFERENCE_ROW inferenceRows[] = {
        { DOCUMENT_ROW_KEYS::SNAP_OBJECT_GEOMETRY, _( "Object geometry" ), &SNAP_INFERENCE_SETTINGS::objectGeometry },
        { DOCUMENT_ROW_KEYS::SNAP_CONSTRUCTION, _( "Construction extensions" ),
          &SNAP_INFERENCE_SETTINGS::constructionExtensions },
        { DOCUMENT_ROW_KEYS::SNAP_TANGENT_NORMAL, _( "Tangent and normal contacts" ),
          &SNAP_INFERENCE_SETTINGS::tangentNormal },
        { DOCUMENT_ROW_KEYS::SNAP_ALIGNMENT, _( "Alignment and equal spacing" ),
          &SNAP_INFERENCE_SETTINGS::alignmentDistribution },
    };

    for( const INFERENCE_ROW& inferenceRow : inferenceRows )
    {
        bool SNAP_INFERENCE_SETTINGS::* member = inferenceRow.member;

        aRows.push_back( DOCUMENT_PROPERTY::Bool(
                DOCUMENT_ROW_GROUPS::SNAP, inferenceRow.key, inferenceRow.label,
                [aInference, member]()
                {
                    return aInference->*member;
                },
                [aInference, member]( bool aOn )
                {
                    aInference->*member = aOn;
                } ) );
    }
}


void AddGridRows( DOCUMENT_PROPERTIES& aRows, const std::function<wxArrayString()>& aGridNames,
                  const std::function<int()>& aGetGridIndex, const std::function<void( int )>& aSelectGrid,
                  const std::function<bool()>& aGetGridVisible, const std::function<void( bool )>& aSetGridVisible )
{
    if( aGridNames && aGetGridIndex && aSelectGrid )
    {
        aRows.push_back( DOCUMENT_PROPERTY::Choice( DOCUMENT_ROW_GROUPS::GRID, DOCUMENT_ROW_KEYS::GRID_CURRENT,
                                                    _( "Grid" ), aGridNames(), aGetGridIndex, aSelectGrid ) );
    }

    if( aGetGridVisible && aSetGridVisible )
    {
        aRows.push_back( DOCUMENT_PROPERTY::Bool( DOCUMENT_ROW_GROUPS::GRID, DOCUMENT_ROW_KEYS::GRID_VISIBLE,
                                                  _( "Visible grid" ), aGetGridVisible, aSetGridVisible ) );
    }
}

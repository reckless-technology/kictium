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

#ifndef NAVIGATION_H
#define NAVIGATION_H

#include <algorithm>

#include <settings/common_settings.h>

/**
 * What the user was doing when one editor sent a selection to the other: it decides what the receiver does with it.
 */
enum class SELECTION_SYNC_CONTEXT
{
    CROSS_SELECT, ///< Cross Select Mode mirrors every selection change as it is made
    EXPLICIT,     ///< A command that sends the selection (Select PCB Components)
    CROSS_PROBE   ///< Tools > Cross Probe: the user picked an object to navigate to
};

/// What an editor does when a selection arrives from the other editor
struct SELECTION_SYNC_PLAN
{
    bool isAccepted = false;        ///< Select the objects at all
    bool doesZoom = false;          ///< Zoom the view to them
    bool doesReposition = false;    ///< Center the view on them without changing the zoom
    bool isDimmed = false;          ///< Dim everything they leave out
    bool doesFocusDocument = false; ///< Bring the editor's window forward
    bool mayChangeSheet = true;     ///< Show another sheet for an object that is not on this one
    int  zoomLevel = 100;           ///< How tightly to zoom, 0 (far) to 100 (close); only with doesZoom
    int  dimmingPercent = 80;       ///< How far the rest is dimmed, 0 (none) to 100 (invisible); only with isDimmed
};

/**
 * Decide what the receiving editor does with a selection, from the Navigation settings.
 *
 * Cross Probe is always accepted, zooms and dims as Highlight Methods say, and leaves the window where it is.
 * Cross Select Mode is accepted while it is on and does only what its sub-options enable, never changes the sheet shown
 * and, with Zooming off, never zooms. An explicit command is accepted; the plan asks nothing more of the receiver, which
 * keeps the editor's own cross-probing options for it.
 */
inline SELECTION_SYNC_PLAN PlanSelectionSync( SELECTION_SYNC_CONTEXT             aContext,
                                              const COMMON_SETTINGS::NAVIGATION& aNavigation )
{
    SELECTION_SYNC_PLAN plan;

    plan.zoomLevel = aNavigation.highlight_zoom_level;
    plan.dimmingPercent = aNavigation.highlight_dim_percent;

    switch( aContext )
    {
    case SELECTION_SYNC_CONTEXT::CROSS_PROBE:
        plan.isAccepted = true;
        plan.doesZoom = aNavigation.highlight_zoom;
        plan.isDimmed = aNavigation.highlight_dim;
        break;

    case SELECTION_SYNC_CONTEXT::CROSS_SELECT:
    {
        const COMMON_SETTINGS::CROSS_SELECT& cross = aNavigation.cross_select;

        plan.isAccepted = cross.enabled;
        plan.mayChangeSheet = false;

        if( cross.enabled )
        {
            plan.doesZoom = cross.zooming;
            plan.isDimmed = cross.dimming;
            plan.doesReposition = cross.reposition && !cross.zooming;
            plan.doesFocusDocument = cross.focus_document;
        }

        break;
    }

    case SELECTION_SYNC_CONTEXT::EXPLICIT: plan.isAccepted = true; break;
    }

    return plan;
}

/// The kinds of object Cross Select Mode mirrors
enum class CROSS_SELECT_KIND
{
    COMPONENT,
    NET,
    PIN
};

inline bool IsCrossSelectKindEnabled( const COMMON_SETTINGS::CROSS_SELECT_KINDS& aKinds, CROSS_SELECT_KIND aKind )
{
    switch( aKind )
    {
    case CROSS_SELECT_KIND::COMPONENT: return aKinds.components;
    case CROSS_SELECT_KIND::NET: return aKinds.nets;
    case CROSS_SELECT_KIND::PIN: return aKinds.pins;
    }

    return false;
}

/**
 * The share of its own color that an object keeps when the Navigation dimming is \a aPercent: 80 % dims to a fifth,
 * 100 % to nothing, 0 % not at all.
 */
inline double DimmedKeepFraction( int aPercent )
{
    return 1.0 - std::clamp( aPercent, 0, 100 ) / 100.0;
}

/**
 * How much larger than the objects the view is made when Cross Probe zooms to them, for the Highlight Methods zoom
 * slider: 1.0 at Close (100), growing to 10.0 at Far (0).
 */
inline double ZoomInflationForLevel( int aLevel )
{
    return 1.0 + 9.0 * ( 100 - std::clamp( aLevel, 0, 100 ) ) / 100.0;
}

#endif // NAVIGATION_H

/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "pcb_grid_menu.h"

#include <cmath>

#include <bitmaps.h>
#include <eda_draw_frame.h>
#include <id.h>
#include <settings/app_settings.h>
#include <tool/actions.h>
#include <tool/grid_menu.h>
#include <tools/pcb_actions.h>
#include <wx/utils.h>


const std::vector<double>& AltiumGridStepsMillimeters()
{
    static const std::vector<double> steps = { 0.0254, 0.127, 0.254, 0.508, 0.635, 1.27, 2.54,
                                               0.025,  0.05,  0.1,   0.25,  0.5,   1.0,  2.5 };
    return steps;
}


int AltiumGridStepIndex( double aStepMillimeters )
{
    const std::vector<double>& steps = AltiumGridStepsMillimeters();

    for( size_t index = 0; index < steps.size(); ++index )
    {
        if( std::abs( steps[index] - aStepMillimeters ) < 0.00005 )
            return static_cast<int>( index );
    }

    return -1;
}


PCB_GRID_MENU::PCB_GRID_MENU( EDA_DRAW_FRAME* aParent ) :
        ACTION_MENU( true ),
        m_parent( aParent )
{
    UpdateTitle();
    SetIcon( BITMAPS::grid_select );
    update();
}


namespace
{
/// The menu ids of the Snap Grid X and Y submenus: one run of ids for X, one for Y, a step each
int snapGridStepIdBase()
{
    static const int base = wxIdManager::ReserveId( 2 * static_cast<int>( AltiumGridStepsMillimeters().size() ) );
    return base;
}


/// Whether the current grid has \a aStepMillimeters as its step on \a aAxis
bool hasStep( const GRID& aGrid, const EDA_IU_SCALE& aScale, bool aIsY, double aStepMillimeters )
{
    const VECTOR2D size = aGrid.ToDouble( aScale );

    return std::abs( aScale.IUTomm( aIsY ? size.y : size.x ) - aStepMillimeters ) < 0.00005;
}
} // namespace


int EncodeSnapGridStep( bool aIsY, int aStepIndex )
{
    return ( aIsY ? SNAP_GRID_STEP_Y_OFFSET : 0 ) + aStepIndex;
}


OPT_TOOL_EVENT PCB_GRID_MENU::eventHandler( const wxMenuEvent& aEvent )
{
    const int stepCount = static_cast<int>( AltiumGridStepsMillimeters().size() );
    const int stepId = aEvent.GetId() - snapGridStepIdBase();

    if( stepId >= 0 && stepId < 2 * stepCount )
    {
        OPT_TOOL_EVENT event( PCB_ACTIONS::snapGridStep.MakeEvent() );
        event->SetParameter<int>( EncodeSnapGridStep( stepId >= stepCount, stepId % stepCount ) );
        return event;
    }

    OPT_TOOL_EVENT event( ACTIONS::gridPreset.MakeEvent() );
    event->SetParameter<int>( aEvent.GetId() - ID_POPUP_GRID_START );
    return event;
}


void PCB_GRID_MENU::UpdateTitle()
{
    SetTitle( _( "Snap Grid" ) );
}


void PCB_GRID_MENU::update()
{
    WINDOW_SETTINGS*   cfg = m_parent->GetWindowSettings( m_parent->config() );
    const int          current = cfg->grid.last_size_idx;
    const EDA_IU_SCALE scale = m_parent->GetIuScale();

    // The submenus go with the items
    Clear();

    // The frame's grids, by the Altium step each one is; the menu id carries the index in the frame's list, which is
    // what the grid preset event takes
    struct ENTRY
    {
        int      m_stepIndex;
        int      m_gridIndex;
        wxString m_text;
    };

    std::vector<ENTRY> entries;
    EDA_UNITS          primaryUnit;
    EDA_UNITS          secondaryUnit;

    m_parent->GetUnitPair( primaryUnit, secondaryUnit );

    for( size_t index = 0; index < cfg->grid.grids.size(); ++index )
    {
        const GRID&    grid = cfg->grid.grids[index];
        const VECTOR2D size = grid.ToDouble( scale );

        if( std::abs( size.x - size.y ) > 1.0 )
            continue;

        const int stepIndex = AltiumGridStepIndex( scale.IUTomm( size.x ) );

        if( stepIndex < 0 )
            continue;

        const wxString text = wxString::Format( wxS( "%s (%s)" ), grid.MessageText( scale, primaryUnit, true ),
                                                grid.MessageText( scale, secondaryUnit, true ) );
        entries.push_back( { stepIndex, static_cast<int>( index ), text } );
    }

    std::sort( entries.begin(), entries.end(),
               []( const ENTRY& aFirst, const ENTRY& aSecond )
               {
                   return aFirst.m_stepIndex < aSecond.m_stepIndex;
               } );

    bool isPastMilSteps = false;

    for( const ENTRY& entry : entries )
    {
        if( !isPastMilSteps && entry.m_stepIndex >= ALTIUM_MIL_GRID_STEP_COUNT )
        {
            if( GetMenuItemCount() > 0 )
                AppendSeparator();

            isPastMilSteps = true;
        }

        const int id = ID_POPUP_GRID_START + entry.m_gridIndex;
        Append( id, entry.m_text, wxEmptyString, wxITEM_CHECK )->Check( entry.m_gridIndex == current );
    }

    if( GetMenuItemCount() > 0 )
        AppendSeparator();

    Add( ACTIONS::gridProperties, false, _( "Grid Properties..." ) );
    Add( ACTIONS::toggleGridOverrides, true, _( "Grid Overrides" ) );

    // Snap Grid X and Snap Grid Y: every Altium step, set on one axis of the current grid
    const GRID* currentGrid =
            current >= 0 && current < static_cast<int>( cfg->grid.grids.size() ) ? &cfg->grid.grids[current] : nullptr;

    for( const bool isY : { false, true } )
    {
        ACTION_MENU* submenu = new ACTION_MENU( true );
        submenu->SetTitle( isY ? _( "Snap Grid Y" ) : _( "Snap Grid X" ) );

        const std::vector<double>& steps = AltiumGridStepsMillimeters();
        const int                  idBase = snapGridStepIdBase() + ( isY ? static_cast<int>( steps.size() ) : 0 );

        for( size_t index = 0; index < steps.size(); ++index )
        {
            if( static_cast<int>( index ) == ALTIUM_MIL_GRID_STEP_COUNT )
                submenu->AppendSeparator();

            const double   stepIU = scale.mmToIU( steps[index] );
            const wxString text = wxString::Format(
                    wxS( "%s (%s)" ), EDA_UNIT_UTILS::UI::MessageTextFromValue( scale, primaryUnit, stepIU ),
                    EDA_UNIT_UTILS::UI::MessageTextFromValue( scale, secondaryUnit, stepIU ) );
            wxMenuItem* item = submenu->Append( idBase + static_cast<int>( index ), text, wxEmptyString, wxITEM_CHECK );

            item->Check( currentGrid && hasStep( *currentGrid, scale, isY, steps[index] ) );
        }

        Add( submenu );
    }
}

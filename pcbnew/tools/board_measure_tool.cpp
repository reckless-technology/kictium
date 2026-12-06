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

#include "board_measure_tool.h"

#include <tuple>
#include <utility>

#include <board.h>
#include <board_item.h>
#include <footprint.h>
#include <gal/graphics_abstraction_layer.h>
#include <pad.h>
#include <pcb_draw_panel_gal.h>
#include <pcb_edit_frame.h>
#include <pcb_painter.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#include <tool/tools_holder.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_grid_helper.h>
#include <tools/pcb_selection_tool.h>
#include <view/view.h>
#include <view/view_controls.h>
#include <widgets/pcb_heads_up_model.h>
#include <widgets/pcb_measure_tags.h>
#include <zone.h>

#include <dialogs/dialog_measure_result.h>

#include "pcb_measure_model.h"


BOARD_MEASURE_TOOL::BOARD_MEASURE_TOOL() :
        PCB_TOOL_BASE( "pcbnew.BoardMeasureTool" )
{
}


void BOARD_MEASURE_TOOL::Reset( RESET_REASON aReason )
{
    // A new board empties the view, which takes the tags with it; the canvas puts them back, and they say nothing
    // about the new board
    if( aReason == MODEL_RELOAD && m_tags )
        m_tags->Clear();
}


void BOARD_MEASURE_TOOL::ensureTagItems()
{
    if( m_areItemsInView )
        return;

    m_tags = std::make_unique<PCB_MEASURE_TAGS>();
    m_preview = std::make_unique<PCB_MEASURE_TAGS>();

    auto currentUnits = [this]()
    {
        return frame()->GetUserUnits();
    };

    m_tags->SetUnitsProvider( currentUnits );
    m_preview->SetUnitsProvider( currentUnits );

    frame()->GetCanvas()->AddPersistentItem( m_tags.get() );
    frame()->GetCanvas()->AddPersistentItem( m_preview.get() );
    m_areItemsInView = true;
}


void BOARD_MEASURE_TOOL::say( const wxString& aPrompt )
{
    frame()->DisplayToolMsg( aPrompt );

    HEADS_UP_MEASURE measure;
    measure.prompt = aPrompt;
    frame()->SetHeadsUpMeasure( measure );
}


void BOARD_MEASURE_TOOL::sayNothing()
{
    frame()->DisplayToolMsg( wxEmptyString );
    frame()->SetHeadsUpMeasure( std::nullopt );
}


BOARD_ITEM* BOARD_MEASURE_TOOL::pickPrimitive( const VECTOR2I& aPosition ) const
{
    const int          margin = KiROUND( getView()->ToWorld( 3.0 ) );
    const PCB_LAYER_ID activeLayer = frame()->GetActiveLayer();
    const LSET         visible = board()->GetVisibleLayers();

    BOARD_ITEM* picked = nullptr;
    int         pickedRank = 0;

    // A lower rank wins; an item off the active layer ranks just behind the same kind on it
    auto consider = [&]( BOARD_ITEM* aItem, int aKindRank )
    {
        if( !( aItem->GetLayerSet() & visible ).any() )
            return;

        const int rank = aKindRank * 2 + ( aItem->IsOnLayer( activeLayer ) ? 0 : 1 );

        if( !picked || rank < pickedRank )
        {
            picked = aItem;
            pickedRank = rank;
        }
    };

    for( FOOTPRINT* footprint : board()->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            if( pad->HitTest( aPosition, margin ) )
                consider( pad, 0 );
        }
    }

    for( PCB_TRACK* track : board()->Tracks() )
    {
        if( track->HitTest( aPosition, margin ) )
            consider( track, track->Type() == PCB_VIA_T ? 1 : 2 );
    }

    for( BOARD_ITEM* drawing : board()->Drawings() )
    {
        if( drawing->Type() == PCB_SHAPE_T && drawing->HitTest( aPosition, margin ) )
            consider( drawing, 3 );
    }

    for( ZONE* zone : board()->Zones() )
    {
        if( zone->IsOnLayer( activeLayer ) && zone->HitTestFilledArea( activeLayer, aPosition, margin ) )
            consider( zone, 4 );
    }

    return picked;
}


bool BOARD_MEASURE_TOOL::reportClearance( const BOARD_ITEM& aFirst, const BOARD_ITEM& aSecond )
{
    const std::optional<MEASURE_CLEARANCE_RESULT> result =
            MeasureClearance( aFirst, aSecond, frame()->GetActiveLayer() );

    if( !result )
    {
        frame()->ShowInfoBarError( _( "There is no clearance between these two objects" ) );
        return false;
    }

    const EDA_UNITS units = frame()->GetUserUnits();

    auto displayPosition = [&]( const BOARD_ITEM& aItem )
    {
        return frame()->GetOriginTransforms().ToDisplayAbs( VECTOR2D( aItem.GetPosition() ) );
    };

    m_tags->Add( BuildClearanceTags( *result ) );
    getView()->Update( m_tags.get(), KIGFX::REPAINT );
    canvas()->Refresh();

    DIALOG_MEASURE_RESULT dialog(
            frame(), _( "Clearance" ),
            BuildClearanceBoxLines(
                    DescribeMeasuredItem( aFirst, result->layerOfFirst, displayPosition( aFirst ), units ),
                    DescribeMeasuredItem( aSecond, result->layerOfSecond, displayPosition( aSecond ), units ),
                    result->distance, units ) );
    dialog.ShowModal();

    return true;
}


int BOARD_MEASURE_TOOL::MeasureDistance( const TOOL_EVENT& aEvent )
{
    if( frame()->IsCurrentTool( ACTIONS::measureTool ) )
        return 0;

    ensureTagItems();

    TOOL_EVENT         originalEvent = aEvent;
    SCOPED_TOOL_PUSHER raii( frame(), originalEvent );

    KIGFX::VIEW_CONTROLS& controls = *getViewControls();
    PCB_GRID_HELPER       grid( m_toolMgr, frame()->GetMagneticItemsSettings() );

    const wxString startPrompt = _( "Select Measure Start Point" );
    const wxString endPrompt = _( "Select Measure End Point" );

    bool     isStartSet = false;
    VECTOR2I start;

    Activate();
    controls.ShowCursor( true );
    controls.SetAutoPan( false );
    controls.CaptureCursor( false );
    controls.ForceCursorPosition( false );

    auto restart = [&]()
    {
        isStartSet = false;
        m_preview->Clear();
        getView()->Update( m_preview.get(), KIGFX::REPAINT );
        controls.SetAutoPan( false );
        controls.CaptureCursor( false );
        say( startPrompt );
    };

    restart();

    while( TOOL_EVENT* evt = Wait() )
    {
        frame()->GetCanvas()->SetCurrentCursor( KICURSOR::MEASURE );
        grid.SetSnap( !evt->Modifier( MD_SHIFT ) );
        grid.SetUseGrid( getView()->GetGAL()->GetGridSnapping() && !evt->DisableGridSnapping() );

        VECTOR2I cursorPos = evt->HasPosition() ? evt->Position() : controls.GetMousePosition();

        if( !evt->IsActivate() && !evt->IsCancelInteractive() )
        {
            cursorPos = grid.ResolveSnap( cursorPos, nullptr ).position;
            controls.ForceCursorPosition( true, cursorPos );
        }
        else
        {
            grid.FullReset();
        }

        if( evt->IsCancelInteractive() || evt->IsClick( BUT_RIGHT ) )
        {
            // The right button, like Esc, ends the command; so does a half-made measurement
            break;
        }
        else if( evt->IsActivate() )
        {
            if( evt->IsMoveTool() )
                frame()->PushTool( originalEvent );

            break;
        }
        else if( evt->IsClick( BUT_LEFT ) || evt->IsAction( &ACTIONS::cursorClick ) )
        {
            if( !isStartSet )
            {
                start = cursorPos;
                isStartSet = true;
                controls.SetAutoPan( true );
                controls.CaptureCursor( true );
                say( endPrompt );
                continue;
            }

            const MEASURE_DISTANCE_RESULT result{ start, cursorPos };
            const EDA_UNITS               units = frame()->GetUserUnits();

            m_tags->Add( BuildDistanceTags( result ) );
            getView()->Update( m_tags.get(), KIGFX::REPAINT );

            restart();
            canvas()->Refresh();

            DIALOG_MEASURE_RESULT dialog( frame(), _( "Measure Distance" ),
                                          BuildMeasureDistanceBoxLines( result, units ) );
            dialog.ShowModal();
        }
        else if( isStartSet
                 && ( evt->IsMotion() || evt->IsDrag( BUT_LEFT ) || evt->IsAction( &ACTIONS::refreshPreview ) ) )
        {
            const MEASURE_DISTANCE_RESULT result{ start, cursorPos };

            m_preview->Clear();
            m_preview->Add( BuildDistanceTags( result ) );
            getView()->Update( m_preview.get(), KIGFX::REPAINT );

            HEADS_UP_MEASURE measure;
            measure.prompt = endPrompt;
            measure.distance = result;
            frame()->SetHeadsUpMeasure( measure );
        }
        else if( evt->IsAction( &ACTIONS::updateUnits ) )
        {
            getView()->Update( m_tags.get(), KIGFX::REPAINT );
            getView()->Update( m_preview.get(), KIGFX::REPAINT );
            evt->SetPassEvent();
        }
        else
        {
            evt->SetPassEvent();
        }
    }

    m_preview->Clear();
    getView()->Update( m_preview.get(), KIGFX::REPAINT );
    sayNothing();

    frame()->GetCanvas()->SetCurrentCursor( KICURSOR::ARROW );
    controls.SetAutoPan( false );
    controls.CaptureCursor( false );
    controls.ForceCursorPosition( false );
    canvas()->Refresh();
    return 0;
}


int BOARD_MEASURE_TOOL::MeasurePrimitives( const TOOL_EVENT& aEvent )
{
    ensureTagItems();

    TOOL_EVENT         originalEvent = aEvent;
    SCOPED_TOOL_PUSHER raii( frame(), originalEvent );

    KIGFX::VIEW_CONTROLS& controls = *getViewControls();

    const wxString firstPrompt = _( "Choose First Primitive" );
    const wxString secondPrompt = _( "Choose Second Primitive" );

    BOARD_ITEM* first = nullptr;

    Activate();
    controls.ShowCursor( true );
    controls.SetAutoPan( false );
    controls.CaptureCursor( false );
    controls.ForceCursorPosition( false );
    frame()->GetCanvas()->SetCurrentCursor( KICURSOR::BULLSEYE );

    say( firstPrompt );

    while( TOOL_EVENT* evt = Wait() )
    {
        frame()->GetCanvas()->SetCurrentCursor( KICURSOR::BULLSEYE );

        if( evt->IsCancelInteractive() || evt->IsClick( BUT_RIGHT ) )
        {
            break;
        }
        else if( evt->IsActivate() )
        {
            if( evt->IsMoveTool() )
                frame()->PushTool( originalEvent );

            break;
        }
        else if( evt->IsClick( BUT_LEFT ) || evt->IsAction( &ACTIONS::cursorClick ) )
        {
            BOARD_ITEM* item = pickPrimitive( evt->HasPosition() ? evt->Position() : controls.GetMousePosition() );

            if( !item )
            {
                // Nothing there: the prompt stays up until a primitive is clicked
                wxBell();
                continue;
            }

            if( !first )
            {
                first = item;
                say( secondPrompt );
                continue;
            }

            const BOARD_ITEM* second = item;
            const BOARD_ITEM* firstItem = first;

            first = nullptr;
            say( firstPrompt );
            reportClearance( *firstItem, *second );
        }
        else
        {
            evt->SetPassEvent();
        }
    }

    sayNothing();
    frame()->GetCanvas()->SetCurrentCursor( KICURSOR::ARROW );
    return 0;
}


int BOARD_MEASURE_TOOL::MeasureSelectedObjects( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    ensureTagItems();

    const PCB_SELECTION& selection = m_toolMgr->GetTool<PCB_SELECTION_TOOL>()->GetSelection();

    if( selection.GetSize() != 2 )
    {
        frame()->ShowInfoBarError( _( "Select two objects to measure between" ) );
        return 0;
    }

    const BOARD_ITEM* first = static_cast<const BOARD_ITEM*>( selection.GetItem( 0 ) );
    const BOARD_ITEM* second = static_cast<const BOARD_ITEM*>( selection.GetItem( 1 ) );

    // The selection keeps no order of its own that a user could know: the one further left (then higher) is first
    const VECTOR2I firstPosition = first->GetPosition();
    const VECTOR2I secondPosition = second->GetPosition();

    if( std::tie( secondPosition.x, secondPosition.y ) < std::tie( firstPosition.x, firstPosition.y ) )
        std::swap( first, second );

    reportClearance( *first, *second );
    return 0;
}


int BOARD_MEASURE_TOOL::UnitsChanged( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    // The tags are made in the editor's units when they are drawn; draw them again
    if( m_areItemsInView )
    {
        getView()->Update( m_tags.get(), KIGFX::REPAINT );
        getView()->Update( m_preview.get(), KIGFX::REPAINT );
    }

    return 0;
}


int BOARD_MEASURE_TOOL::ClearMeasurements( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    if( m_tags && !m_tags->IsEmpty() )
    {
        m_tags->Clear();
        getView()->Update( m_tags.get(), KIGFX::REPAINT );
        canvas()->Refresh();
    }

    return 0;
}


void BOARD_MEASURE_TOOL::setTransitions()
{
    Go( &BOARD_MEASURE_TOOL::MeasureDistance, ACTIONS::measureTool.MakeEvent() );
    Go( &BOARD_MEASURE_TOOL::MeasurePrimitives, PCB_ACTIONS::measurePrimitives.MakeEvent() );
    Go( &BOARD_MEASURE_TOOL::MeasureSelectedObjects, PCB_ACTIONS::measureSelectedObjects.MakeEvent() );
    Go( &BOARD_MEASURE_TOOL::ClearMeasurements, PCB_ACTIONS::clearMeasurements.MakeEvent() );
    Go( &BOARD_MEASURE_TOOL::UnitsChanged, ACTIONS::updateUnits.MakeEvent() );
}

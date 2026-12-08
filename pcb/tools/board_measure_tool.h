/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef BOARD_MEASURE_TOOL_H
#define BOARD_MEASURE_TOOL_H

#include <memory>

#include <math/vector2d.h>
#include <tools/pcb_tool_base.h>

class BOARD_ITEM;
class PCB_MEASURE_TAGS;


/**
 * The Altium-style measuring commands of the PCB editor (issue 302): Measure Distance (Ctrl+M), Measure Primitives and
 * Measure Selected Objects.
 *
 * Measure Distance asks for a start point and an end point, shows the distance in the heads-up display while the end
 * point moves, and shows a result box when it is chosen. Measure Primitives asks for two primitives and measures the
 * clearance between their edges with the design rule checker's own shape code. Both leave their tags on the board and
 * start over until the right button or Esc ends them; the tags stay until #ClearMeasurements, which Shift+C reaches
 * through Clear Net Highlighting.
 */
class BOARD_MEASURE_TOOL : public PCB_TOOL_BASE
{
public:
    BOARD_MEASURE_TOOL();

    void Reset( RESET_REASON aReason ) override;

    int MeasureDistance( const TOOL_EVENT& aEvent );
    int MeasurePrimitives( const TOOL_EVENT& aEvent );
    int MeasureSelectedObjects( const TOOL_EVENT& aEvent );
    int ClearMeasurements( const TOOL_EVENT& aEvent );
    int UnitsChanged( const TOOL_EVENT& aEvent );

    /// The tags on the board now, none after Shift+C
    const PCB_MEASURE_TAGS* GetTags() const { return m_tags.get(); }

private:
    void setTransitions() override;

    /// The tags and the preview are items of the view; make them when the view is there and keep them for the frame
    void ensureTagItems();

    /// The primitive under a point: pads, then vias, tracks, drawings and zones; one on the active layer first
    BOARD_ITEM* pickPrimitive( const VECTOR2I& aPosition ) const;

    /// Measure two items, show the box and leave the tag. Returns false when there is nothing to measure between them.
    bool reportClearance( const BOARD_ITEM& aFirst, const BOARD_ITEM& aSecond );

    /// The prompt in the status bar and in the heads-up display
    void say( const wxString& aPrompt );
    void sayNothing();

    std::unique_ptr<PCB_MEASURE_TAGS> m_tags;
    std::unique_ptr<PCB_MEASURE_TAGS> m_preview;
    bool                              m_areItemsInView = false;
};

#endif // BOARD_MEASURE_TOOL_H

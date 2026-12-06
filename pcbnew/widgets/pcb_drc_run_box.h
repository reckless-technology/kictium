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

#ifndef PCB_DRC_RUN_BOX_H
#define PCB_DRC_RUN_BOX_H

#include <view/view_item.h>

#include <gal/color4d.h>
#include <math/vector2d.h>

#include <widgets/pcb_heads_up_model.h>


/**
 * The box over the canvas that a long on-line design rule check shows (Altium-style note, 5.2): DRC, the violations
 * so far, what is being checked, a progress bar and Cancel.  It is drawn in screen space like the heads-up display and
 * is a drawing only: Cancel is a button that is drawn, and the run is cancelled by the editor, which sees the click.
 */
class PCB_DRC_RUN_BOX : public KIGFX::VIEW_ITEM
{
public:
    PCB_DRC_RUN_BOX() = default;

    /// Say what \a aState says. Returns false, and changes nothing, when it is what the box already says.
    bool SetState( const DRC_RUN_BOX_STATE& aState );

    /// Show or hide the box. Returns whether that changed anything.
    bool SetShown( bool aIsShown );
    bool IsShown() const { return m_isShown; }

    /// The canvas background the box is drawn against. Returns whether that changed anything.
    bool SetBackground( const KIGFX::COLOR4D& aBackground );

    /**
     * True when \a aScreenPoint, in the canvas's screen coordinates (what the view maps to the world), is on the drawn
     * Cancel of the box as it is shown on a canvas of \a aCanvasSize.  False while the box is hidden.
     */
    bool IsOnCancel( const VECTOR2D& aScreenPoint, const VECTOR2I& aCanvasSize ) const;

    // VIEW_ITEM
    wxString         GetClass() const override { return wxS( "PCB_DRC_RUN_BOX" ); }
    const BOX2I      ViewBBox() const override;
    void             ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;
    std::vector<int> ViewGetLayers() const override;
    double           ViewGetLOD( int aLayer, const KIGFX::VIEW* aView ) const override;

private:
    /// Where the parts of the box are, in screen coordinates, on a canvas of a given size
    struct LAYOUT
    {
        VECTOR2D origin;           ///< the panel's top left corner
        VECTOR2D size;             ///< the panel's width and height
        double   textLeft = 0.0;   ///< where the text rows and the bar start
        double   textTop = 0.0;    ///< the top of the first text row
        double   rowHeight = 0.0;  ///< from one row to the next
        double   lineHeight = 0.0; ///< the height of a row of text
        double   barTop = 0.0;     ///< the bar's top: the bar row is the last
        double   barRight = 0.0;   ///< the bar's right edge, where Cancel's place starts
        VECTOR2D cancelOrigin;     ///< where Cancel is written
        VECTOR2D cancelSize;       ///< the place Cancel takes, which a click on it falls in
    };

    LAYOUT layout( const VECTOR2I& aCanvasSize, size_t aLineCount, int aWidestLine ) const;

    DRC_RUN_BOX_STATE m_state;
    bool              m_isShown = false;
    KIGFX::COLOR4D    m_background = KIGFX::COLOR4D( 0.0, 0.0, 0.0, 1.0 );
};

#endif // PCB_DRC_RUN_BOX_H

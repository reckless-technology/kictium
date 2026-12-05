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


#ifndef DIALOG_CARTESIAN_GRID_EDITOR_H
#define DIALOG_CARTESIAN_GRID_EDITOR_H

#include <functional>

#include <dialog_shim.h>
#include <eda_units.h>
#include <tools/pcb_snap_grid.h>

class COLOR_SWATCH;
class wxButton;
class wxChoice;
class wxComboBox;
class wxTextCtrl;
class wxCheckBox;

/**
 * Altium's modal Cartesian Grid Editor: the name of the grid, Step X and Step Y with the button that links them, the
 * grid's style, color and multiplier with Reset to Default, Lighter and Darker, and OK, Cancel and Apply. The dialog
 * only edits a CARTESIAN_GRID_VALUES; the callback puts them into the editor, and runs for OK and for Apply.
 */
class DIALOG_CARTESIAN_GRID_EDITOR : public DIALOG_SHIM
{
public:
    using APPLY_FUNCTION = std::function<void( const CARTESIAN_GRID_VALUES& )>;

    /**
     * @param aValues       what the dialog starts with.
     * @param aDefaultColor the grid color of the theme, which Reset to Default puts back.
     * @param aBackground   the canvas color, which the color swatch is drawn on.
     */
    DIALOG_CARTESIAN_GRID_EDITOR( wxWindow* aParent, const EDA_IU_SCALE& aScale, EDA_UNITS aUnits,
                                  const CARTESIAN_GRID_VALUES& aValues, const KIGFX::COLOR4D& aDefaultColor,
                                  const KIGFX::COLOR4D& aBackground, APPLY_FUNCTION aApply );

    bool TransferDataFromWindow() override;

    /// The dialog's values as they stand, or false and a message when a step is not a size
    bool GetValues( CARTESIAN_GRID_VALUES& aValues, wxString* aError ) const;

private:
    void     fillSteps( wxComboBox* aCombo );
    void     setStep( wxComboBox* aCombo, double aStepMillimeters );
    bool     readStep( wxComboBox* aCombo, double& aStepMillimeters ) const;
    void     updateLinked();
    void     onApply();
    wxString multiplierText( int aMultiplier ) const;

    EDA_IU_SCALE   m_scale;
    EDA_UNITS      m_units;
    KIGFX::COLOR4D m_defaultColor;
    APPLY_FUNCTION m_apply;

    wxTextCtrl*   m_name;
    wxComboBox*   m_stepX;
    wxComboBox*   m_stepY;
    wxCheckBox*   m_link;
    wxChoice*     m_style;
    COLOR_SWATCH* m_swatch;
    wxChoice*     m_multiplier;
};

#endif // DIALOG_CARTESIAN_GRID_EDITOR_H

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
#ifndef DIALOG_SYMBOL_WIZARD_H
#define DIALOG_SYMBOL_WIZARD_H

#include <memory>
#include <vector>

#include <dialog_shim.h>
#include <symbol_editor/symbol_wizard_model.h>

class LIB_SYMBOL;
class SPLIT_BUTTON;
class SYMBOL_EDIT_FRAME;
class SYMBOL_PREVIEW_WIDGET;
class WX_GRID;
class wxCheckBox;
class wxChoice;
class wxGridEvent;
class wxKeyEvent;
class wxSpinCtrl;
class wxSpinEvent;

/**
 * Altium's Symbol Wizard (Tools > Symbol Wizard, Altium-style note, #symbol-editor): the Number of Pins and the Layout
 * Style, the pin grid (Position, Group, Display Name, Designator, Electrical Type, Description, Side), Smart Paste
 * (Ctrl+Shift+V), a live preview, and Place with its menu (Place Symbol, Place New Symbol, Place New Part). What it
 * edits is symbol_wizard_model.h's.
 */
class DIALOG_SYMBOL_WIZARD : public DIALOG_SHIM
{
public:
    DIALOG_SYMBOL_WIZARD( SYMBOL_EDIT_FRAME* aFrame );
    ~DIALOG_SYMBOL_WIZARD() override;

    /// What Place's menu offers.
    enum class PLACE
    {
        SYMBOL,     ///< the pins and body into the symbol on the canvas, in the unit shown
        NEW_SYMBOL, ///< a new symbol in the library, Component_1 or the next free number
        NEW_PART    ///< a new unit of the symbol on the canvas
    };

    /// Place as Place's menu entry \a aPlace does; false, with the reason shown, when it cannot.
    bool Place( PLACE aPlace );

    const std::vector<SYMBOL_WIZARD_PIN>& GetPins() const { return m_pins; }

protected:
    /// Ctrl+Shift+V is Smart Paste; the other keys are the dialog's.
    void OnCharHook( wxKeyEvent& aEvent ) override;

private:
    /// Fill the grid from the pins, and the preview.
    void showPins();
    void updatePreview();

    void onPinCountChanged( wxSpinEvent& aEvent );
    void onLayoutChanged( wxCommandEvent& aEvent );
    void onCellChanged( wxGridEvent& aEvent );
    void onCancel( wxCommandEvent& aEvent );

    /// Smart Paste: the clipboard's rows as the pins.
    void smartPaste();

    SYMBOL_WIZARD_LAYOUT layout() const;

    SYMBOL_EDIT_FRAME*             m_frame;
    std::vector<SYMBOL_WIZARD_PIN> m_pins;
    std::unique_ptr<LIB_SYMBOL>    m_previewSymbol;

    wxSpinCtrl*            m_pinCount;
    wxChoice*              m_layoutChoice;
    WX_GRID*               m_grid;
    SYMBOL_PREVIEW_WIDGET* m_preview;
    wxCheckBox*            m_continueEditing;
    SPLIT_BUTTON*          m_placeButton;
};

#endif // DIALOG_SYMBOL_WIZARD_H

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
#ifndef SYMBOL_WIZARD_MODEL_H
#define SYMBOL_WIZARD_MODEL_H

#include <functional>
#include <memory>
#include <vector>

#include <wx/arrstr.h> // for MSVC to see std::vector<wxString> is exported from wx
#include <wx/string.h>

#include <pin_type.h>

class LIB_SYMBOL;
class SCH_ITEM;

/**
 * What Altium's Symbol Wizard (Tools > Symbol Wizard, Altium-style note, #symbol-editor) edits and makes, with no
 * window: a list of pins, a layout style that puts them on the body's sides, Smart Paste from a spreadsheet, and the
 * pins and body it places.
 */

/// The Layout Style drop-down, in Altium's order.
enum class SYMBOL_WIZARD_LAYOUT
{
    DUAL_IN_LINE,
    QUAD_SIDE,
    CONNECTOR_ZIG_ZAG,
    CONNECTOR,
    SINGLE_IN_LINE,
    MANUAL ///< each pin on the side its row gives
};

/// The side of the body a pin is on.
enum class SYMBOL_WIZARD_SIDE
{
    LEFT,
    RIGHT,
    TOP,
    BOTTOM
};

/// One row of the pin grid. Its Position is its place in the list, from 1.
struct SYMBOL_WIZARD_PIN
{
    wxString           m_group;       ///< the wizard's grouping only: a KiCad pin has no group
    wxString           m_displayName; ///< the pin's name
    wxString           m_designator;  ///< the pin's number
    ELECTRICAL_PINTYPE m_type = ELECTRICAL_PINTYPE::PT_INPUT;
    wxString           m_description; ///< the wizard's only: a KiCad pin has no description
    SYMBOL_WIZARD_SIDE m_side = SYMBOL_WIZARD_SIDE::LEFT;
};

/// The Layout Style names, in SYMBOL_WIZARD_LAYOUT's order.
wxArrayString SymbolWizardLayoutNames();

/// The Side names, in SYMBOL_WIZARD_SIDE's order.
wxArrayString SymbolWizardSideNames();

/// The pin grid's columns: Position, Group, Display Name, Designator, Electrical Type, Description, Side.
wxArrayString SymbolWizardColumns();

/// The side \a aLayout puts pin \a aIndex (from 0) of \a aCount on; MANUAL gives LEFT.
SYMBOL_WIZARD_SIDE SymbolWizardSide( SYMBOL_WIZARD_LAYOUT aLayout, int aIndex, int aCount );

/**
 * Make the list \a aCount pins long, as the Number of Pins box does: new pins are numbered on from the last, Input, and
 * pins past the count go. Unless \a aLayout is MANUAL, every pin is then put on the side the layout gives it.
 */
void SetSymbolWizardPinCount( std::vector<SYMBOL_WIZARD_PIN>& aPins, int aCount, SYMBOL_WIZARD_LAYOUT aLayout );

/// Put every pin on the side \a aLayout gives it; MANUAL changes nothing.
void ApplySymbolWizardLayout( std::vector<SYMBOL_WIZARD_PIN>& aPins, SYMBOL_WIZARD_LAYOUT aLayout );

/**
 * Smart Paste: replace the pins with the rows of \a aText, copied from a spreadsheet (tab-separated, a row a line). A
 * first row of column names (any of the grid's, case ignored) says which column is which; without one the columns are
 * the grid's after Position. Electrical types are matched by KiCad's names and Altium's (IO, HiZ, Power and the like).
 *
 * @param aIsSideGiven set true when the text gave sides, so the caller can switch the layout to Manual.
 * @return the number of pins pasted; 0, changing nothing, when the text has no rows.
 */
int SmartPasteSymbolWizardPins( std::vector<SYMBOL_WIZARD_PIN>& aPins, const wxString& aText, bool& aIsSideGiven );

/**
 * The pins and the body the wizard places, for unit \a aUnit and body style \a aBodyStyle of \a aParent: each pin
 * 100 mils long on its side, 100 mils apart, in the layout's order round the body (down the left, along the bottom, up
 * the right and back along the top, as an IC's pins are numbered; a zig-zag connector's two columns side by side), and
 * a rectangle sized to hold them, centered on the origin, every pin's end on the 100 mil grid.
 */
std::vector<std::unique_ptr<SCH_ITEM>> BuildSymbolWizardItems( const std::vector<SYMBOL_WIZARD_PIN>& aPins,
                                                               SYMBOL_WIZARD_LAYOUT aLayout, LIB_SYMBOL* aParent,
                                                               int aUnit, int aBodyStyle );

/// A symbol named \a aName holding BuildSymbolWizardItems' pins and body, with the reference U: the preview, and Place
/// New Symbol.
std::unique_ptr<LIB_SYMBOL> BuildSymbolWizardSymbol( const wxString& aName, const std::vector<SYMBOL_WIZARD_PIN>& aPins,
                                                     SYMBOL_WIZARD_LAYOUT aLayout );

/// The name Place New Symbol gives, as Altium names a new component: Component_1, or the first number not in use.
wxString SymbolWizardNewSymbolName( const std::function<bool( const wxString& aName )>& aIsInUse );

#endif // SYMBOL_WIZARD_MODEL_H

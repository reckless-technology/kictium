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
#ifndef SYMBOL_MODEL_LIST_H
#define SYMBOL_MODEL_LIST_H

#include <vector>

#include <wx/string.h>

class LIB_SYMBOL;

/// What a model of a symbol is, which decides what Edit and Remove do with it.
enum class SYMBOL_MODEL_KIND
{
    FOOTPRINT,
    SIMULATION
};

/// One row of the symbol editor's Editor pane (Altium-style note, #symbol-editor): a model the symbol carries.
struct SYMBOL_MODEL_ROW
{
    SYMBOL_MODEL_KIND m_kind;
    wxString          m_model;       ///< the footprint's name, or the simulation model's name or device
    wxString          m_type;        ///< Footprint or Simulation
    wxString          m_location;    ///< the footprint's library, or the simulation model's library file
    wxString          m_description; ///< for a simulation model, its device and type
};

/// The pane's column titles, in order: Model, Type, Location, Description.
std::vector<wxString> SymbolModelColumns();

/**
 * The models a symbol carries, footprint first. A KiCad symbol holds one footprint (its Footprint field) and at most one
 * simulation model (its Sim fields); a model inferred from the reference and value, which the simulator would use, is
 * not one the symbol carries and is not listed.
 */
std::vector<SYMBOL_MODEL_ROW> SymbolModelRows( const LIB_SYMBOL& aSymbol );

/// The names of the fields that hold a simulation model, which Remove takes away together.
std::vector<wxString> SimulationModelFieldNames();

#endif // SYMBOL_MODEL_LIST_H

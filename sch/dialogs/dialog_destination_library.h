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
#ifndef DIALOG_DESTINATION_LIBRARY_H
#define DIALOG_DESTINATION_LIBRARY_H

#include <vector>

#include <wx/string.h>

#include <dialog_shim.h>
#include <symbol_editor/destination_library.h>

class wxButton;
class wxTreeListCtrl;
class wxTreeListEvent;

/**
 * Altium's Destination Library dialog, which Copy Component and Move Component open (Altium-style note,
 * #symbol-editor): the libraries a symbol can go to, under "Schematic Library Documents", with columns Document Name
 * and Document Path. OK stays disabled until a library is chosen.
 */
class DIALOG_DESTINATION_LIBRARY : public DIALOG_SHIM
{
public:
    DIALOG_DESTINATION_LIBRARY( wxWindow* aParent, const std::vector<DESTINATION_LIBRARY>& aLibraries );

    /// The library chosen; empty when none is.
    wxString GetDestination() const;

private:
    void onSelectionChanged( wxTreeListEvent& aEvent );
    void onItemActivated( wxTreeListEvent& aEvent );

    std::vector<DESTINATION_LIBRARY> m_libraries;
    wxTreeListCtrl*                  m_tree;
    wxButton*                        m_okButton;
};

#endif // DIALOG_DESTINATION_LIBRARY_H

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

#ifndef PCB_DOCUMENT_H
#define PCB_DOCUMENT_H

#include <wx/string.h>

class wxWindow;

/**
 * One document shown as a tab in the PCB editor: the board itself, and later the documents the editor owns beside it.
 *
 * The host owns the documents. A document supplies the window shown while its tab is active; the host reparents that
 * window into its content area once, when the document is added, and afterwards only shows and hides it.
 */
class PCB_DOCUMENT
{
public:
    virtual ~PCB_DOCUMENT() = default;

    /// A key unique among the host's documents. Adding a document whose key is already open raises the open one.
    virtual wxString GetKey() const = 0;

    /// The text of the tab.
    virtual wxString GetTitle() const = 0;

    /// True when the tab shows the modified mark.
    virtual bool IsModified() const = 0;

    /// The window shown in the content area while this document is active.
    virtual wxWindow* GetWindow() = 0;

    /// The document became the active one, and its window is shown.
    virtual void OnActivate() {}

    /// Another document is about to become active, and this window is about to be hidden.
    virtual void OnDeactivate() {}

    /**
     * The tab's close button was pressed or the document is being closed.
     *
     * @return true when the host may remove the document now. A document that closes itself some other way, as the board
     *         does by closing the editor window, returns false.
     */
    virtual bool RequestClose() = 0;

    /// True when Undo and Redo act on the board while this document is active.
    virtual bool UsesBoardUndo() const { return false; }
};

#endif // PCB_DOCUMENT_H

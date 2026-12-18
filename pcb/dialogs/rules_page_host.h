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

#ifndef RULES_PAGE_HOST_H
#define RULES_PAGE_HOST_H

#include <wx/string.h>

#include <drc/rule_editor/drc_rule_kinds.h>

class wxWindow;


/**
 * What the rules editor offers the pages of limits and defaults it holds (Board Minimums, Solder Mask/Paste): a way to
 * show the rules that also set a value they edit.
 *
 * A page finds its host in its parent chain (#Find), so it needs neither to know the editor nor to sit in a
 * #PAGED_DIALOG, which the rules editor is not (#768).
 */
class RULES_PAGE_HOST
{
public:
    virtual ~RULES_PAGE_HOST() = default;

    /// Show the node of a kind of rule in the editor's tree, and with it the table of that kind's rules
    virtual bool ShowKind( DRC_RULE_KIND_ID aKind ) = 0;

    /// Show a rule of the rules file in the editor's tree, and with it its page
    virtual bool ShowDocumentRule( int aDocumentIndex ) = 0;

    /// Show the value a net class sets for a kind of rule, as its row in the kind's table
    virtual bool ShowNetClassValue( DRC_RULE_KIND_ID aKind, const wxString& aNetClass ) = 0;

    /// The host that holds aWindow, or nullptr when it is not in one
    static RULES_PAGE_HOST* Find( wxWindow* aWindow );

    /**
     * Puts a link at the field's right edge that shows the node of a kind of rule in the host, which edits the same
     * value. The field stays editable: the value can be set in either place.
     *
     * @param aSlot is where the link sits among the icons at the field's right edge.
     */
    static void LinkToKind( wxWindow* aField, DRC_RULE_KIND_ID aKind, int aSlot = 1 );
};

#endif // RULES_PAGE_HOST_H

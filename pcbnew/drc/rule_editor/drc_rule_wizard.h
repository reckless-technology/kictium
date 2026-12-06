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

#ifndef DRC_RULE_WIZARD_H
#define DRC_RULE_WIZARD_H

#include <vector>

#include <wx/string.h>

#include "drc_rule_kinds.h"
#include "drc_rule_view.h"

class DRC_RULE_DOCUMENT;


/// The scope choices of the Rule Wizard's third page, in the order the page lists them (design section 4.3)
enum class DRC_WIZARD_SCOPE_CHOICE
{
    WHOLE_BOARD,
    ONE_NET,
    FEW_NETS,
    NET_ON_LAYER,
    NET_IN_COMPONENT,
    ADVANCED
};


/**
 * What the Rule Wizard collects: a rule to be added to the rules document, with no value. The value is the kind's
 * default, edited afterwards on the rule's page.
 */
struct DRC_WIZARD_RULE
{
    DRC_RULE_KIND_ID m_kind = DRC_RULE_KIND_ID::CLEARANCE;
    wxString         m_name;
    wxString         m_comment;

    DRC_WIZARD_SCOPE_CHOICE m_scopeChoice = DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD;

    wxString              m_net;       ///< 1 Net, A Net on a Particular Layer, A Net in a Particular Component
    std::vector<wxString> m_nets;      ///< A Few Nets
    wxString              m_layer;     ///< A Net on a Particular Layer: the layer's name
    wxString              m_component; ///< A Net in a Particular Component: the reference
    wxString              m_query;     ///< Advanced: the condition, written as the rules language

    /// 1 is the rule that wins within its kind
    int m_priority = 1;
};


/**
 * The logic behind the Rule Wizard (`D` `W`), with no GUI: the scope a choice stands for, where in the document a rule
 * of a given priority goes, and adding the rule through the same document and view the editor uses.
 *
 * Scopes are stored in KiCad's rule language; the Altium spelling is only how the tables show them.
 */
class DRC_RULE_WIZARD
{
public:
    /// True when a rule of the kind can be added: it has a page and is not a fixed row
    static bool CanAdd( const DRC_RULE_KIND& aKind );

    /// `<Kind>_<n>` for the first n that no rule of the document is called
    static wxString UniqueName( const DRC_RULE_DOCUMENT& aDocument, const DRC_RULE_KIND& aKind );

    /// The first object's scope the wizard's choice stands for
    static DRC_RULE_SCOPES BuildScopes( const DRC_WIZARD_RULE& aRule );

    /// The condition of the rule, in the rules language
    static wxString BuildCondition( const DRC_WIZARD_RULE& aRule );

    /// The layer clause of the rule: the layer of A Net on a Particular Layer, else empty
    static wxString BuildLayerSource( const DRC_WIZARD_RULE& aRule );

    /// The priority a rule can be given among aKind's rules: from 1 to one more than the document's rules of the kind
    static int ClampPriority( const DRC_RULE_VIEW& aView, DRC_RULE_KIND_ID aKind, int aPriority );

    /**
     * The index in the document at which a rule must be inserted to have priority aPriority among the rules of its
     * kind (the later in the file, the higher the priority). Net class and default rows always rank below a rule of
     * the document, so the priority is limited to one more than the document's rules of the kind.
     *
     * @param aView must be current with the document.
     */
    static int InsertionIndex( const DRC_RULE_DOCUMENT& aDocument, const DRC_RULE_VIEW& aView, DRC_RULE_KIND_ID aKind,
                               int aPriority );

    /**
     * Add the rule to the document at its priority. The constraint takes the kind's default value, which is what the
     * board's default row holds where there is one.
     *
     * @param aView is rebuilt first, and again by the caller as it needs.
     * @return the rule's index in the document, or -1 when the kind takes no rule or the document is held as text.
     */
    static int Add( DRC_RULE_DOCUMENT& aDocument, DRC_RULE_VIEW& aView, const DRC_WIZARD_RULE& aRule );
};

#endif // DRC_RULE_WIZARD_H

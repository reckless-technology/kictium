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

#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <wx/panel.h>

#include <drc/rule_editor/drc_polygon_connect.h>

class EDA_DRAW_FRAME;
class UNIT_BINDER;
class wxChoice;
class wxTextCtrl;


/**
 * The Constraints form of a Polygon Connect Style rule (design section 3.2): the connect style, the relief gap, the
 * spoke width and the fewest spokes. A Power Plane Connect Style rule is the same panel, its layer clause being part of
 * the rule text the panel leaves alone.
 *
 * The lengths are in the board editor's units through UNIT_BINDER. A field left empty is a value the rule does not set.
 * The panel only holds the four values; the rule page writes them into the rule with DRC_POLYGON_CONNECT::Write().
 */
class PANEL_POLYGON_CONNECT : public wxPanel
{
public:
    PANEL_POLYGON_CONNECT( wxWindow* aParent, EDA_DRAW_FRAME* aFrame );
    ~PANEL_POLYGON_CONNECT() override;

    /// Show the values without calling the change callback
    void SetValues( const DRC_POLYGON_CONNECT& aValues );

    /// The values as shown
    DRC_POLYGON_CONNECT GetValues() const;

    /// Set when the person changes a field
    void SetChangeCallback( std::function<void()> aCallback ) { m_changed = std::move( aCallback ); }

private:
    void onChange();

    wxChoice*   m_style;
    wxTextCtrl* m_gapCtrl;
    wxTextCtrl* m_widthCtrl;
    wxTextCtrl* m_spokesCtrl;

    std::unique_ptr<UNIT_BINDER> m_gap;
    std::unique_ptr<UNIT_BINDER> m_width;

    std::function<void()> m_changed;
    bool                  m_isSettingUp = false;
};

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


#include "pcb_snap_toggles.h"

#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <algorithm>

#include <wx/display.h>
#include <wx/event.h>
#include <wx/gdicmn.h>
#include <wx/sizer.h>
#include <wx/translation.h>
#include <wx/intl.h>


const std::vector<SNAP_TOGGLE>& SnapToggles()
{
    static const wxString noEquivalent = _( "Kictium's snapping has no equivalent of this yet" );
    static const wxString tracks = wxEmptyString;

    static const std::vector<SNAP_TOGGLE> toggles = {
        { SNAP_TOGGLE_ID::GRIDS, _( "Grids" ), true, true, tracks },
        { SNAP_TOGGLE_ID::GUIDES, _( "Guides" ), false, false, noEquivalent },
        { SNAP_TOGGLE_ID::AXES, _( "Axes" ), false, true, tracks },
        { SNAP_TOGGLE_ID::TRACK_VERTICES, _( "Track Vertices" ), true, true, tracks },
        { SNAP_TOGGLE_ID::TRACK_LINES, _( "Track Lines" ), false, true, tracks },
        { SNAP_TOGGLE_ID::ARC_CENTERS, _( "Arc Centers" ), true, false, noEquivalent },
        { SNAP_TOGGLE_ID::INTERSECTIONS, _( "Intersections" ), true, false, noEquivalent },
        { SNAP_TOGGLE_ID::PAD_CENTERS, _( "Pad Centers" ), true, true, tracks },
        { SNAP_TOGGLE_ID::PAD_VERTICES, _( "Pad Vertices" ), false, false, noEquivalent },
        { SNAP_TOGGLE_ID::PAD_EDGES, _( "Pad Edges" ), false, false, noEquivalent },
        { SNAP_TOGGLE_ID::VIA_CENTERS, _( "Via Centers" ), true, false, noEquivalent },
        { SNAP_TOGGLE_ID::TEXTS, _( "Texts" ), false, false, noEquivalent },
        { SNAP_TOGGLE_ID::REGIONS, _( "Regions" ), true, false, noEquivalent },
        { SNAP_TOGGLE_ID::BOARD_SHAPE, _( "Board Shape" ), false, true, tracks },
        { SNAP_TOGGLE_ID::FOOTPRINT_ORIGINS, _( "Footprint Origins" ), false, false, noEquivalent },
        { SNAP_TOGGLE_ID::BODY_SNAP_POINTS_3D, _( "3D Body Snap Points" ), false, false, noEquivalent },
    };

    return toggles;
}


bool IsSnapToggleOn( SNAP_TOGGLE_ID aId, const SNAP_TOGGLE_SETTINGS& aSettings )
{
    switch( aId )
    {
    case SNAP_TOGGLE_ID::GRIDS: return aSettings.m_isGridSnapping;
    case SNAP_TOGGLE_ID::AXES: return aSettings.m_isAxisAlignment;

    // KiCad snaps to a track's ends and to its line with the one Tracks setting
    case SNAP_TOGGLE_ID::TRACK_VERTICES:
    case SNAP_TOGGLE_ID::TRACK_LINES: return aSettings.m_magnetic.tracks != MAGNETIC_OPTIONS::NO_EFFECT;

    case SNAP_TOGGLE_ID::PAD_CENTERS: return aSettings.m_magnetic.pads != MAGNETIC_OPTIONS::NO_EFFECT;
    case SNAP_TOGGLE_ID::BOARD_SHAPE: return aSettings.m_magnetic.graphics;
    default: return false;
    }
}


bool SetSnapToggle( SNAP_TOGGLE_ID aId, bool aIsOn, SNAP_TOGGLE_SETTINGS& aSettings )
{
    const MAGNETIC_OPTIONS option = aIsOn ? MAGNETIC_OPTIONS::CAPTURE_ALWAYS : MAGNETIC_OPTIONS::NO_EFFECT;

    switch( aId )
    {
    case SNAP_TOGGLE_ID::GRIDS: aSettings.m_isGridSnapping = aIsOn; return true;
    case SNAP_TOGGLE_ID::AXES: aSettings.m_isAxisAlignment = aIsOn; return true;

    case SNAP_TOGGLE_ID::TRACK_VERTICES:
    case SNAP_TOGGLE_ID::TRACK_LINES: aSettings.m_magnetic.tracks = option; return true;

    case SNAP_TOGGLE_ID::PAD_CENTERS: aSettings.m_magnetic.pads = option; return true;
    case SNAP_TOGGLE_ID::BOARD_SHAPE: aSettings.m_magnetic.graphics = aIsOn; return true;
    default: return false;
    }
}


namespace
{
class SNAP_TOGGLE_PANEL : public wxDialog
{
public:
    SNAP_TOGGLE_PANEL( wxWindow* aParent, SNAP_TOGGLE_SETTINGS& aSettings ) :
            wxDialog( aParent, wxID_ANY, _( "Snapping" ), wxDefaultPosition, wxDefaultSize, wxCAPTION | wxSTAY_ON_TOP ),
            m_settings( aSettings )
    {
        wxBoxSizer* sizer = new wxBoxSizer( wxVERTICAL );

        for( const SNAP_TOGGLE& toggle : SnapToggles() )
        {
            wxCheckBox* box = new wxCheckBox( this, wxID_ANY, toggle.m_label );
            box->SetName( toggle.m_label );
            box->SetValue( toggle.m_isSupported ? IsSnapToggleOn( toggle.m_id, m_settings ) : toggle.m_isOnByDefault );

            if( !toggle.m_isSupported )
            {
                box->Enable( false );
                box->SetToolTip( toggle.m_unsupportedReason );
            }
            else
            {
                const SNAP_TOGGLE_ID id = toggle.m_id;

                box->Bind( wxEVT_CHECKBOX,
                           [this, id]( wxCommandEvent& aEvent )
                           {
                               SetSnapToggle( id, aEvent.IsChecked(), m_settings );
                           } );
            }

            sizer->Add( box, 0, wxALL, 4 );
        }

        SetSizerAndFit( sizer );

        // At the pointer, pulled back inside the display it is on
        wxPoint      position = wxGetMousePosition();
        const int    display = wxDisplay::GetFromPoint( position );
        const wxRect area = wxDisplay( display == wxNOT_FOUND ? 0 : display ).GetClientArea();
        const wxSize size = GetSize();

        position.x = std::max( area.GetLeft(), std::min( position.x, area.GetRight() - size.x + 1 ) );
        position.y = std::max( area.GetTop(), std::min( position.y, area.GetBottom() - size.y + 1 ) );
        Move( position );

        // Esc closes it, whichever control has the focus
        Bind( wxEVT_CHAR_HOOK,
              [this]( wxKeyEvent& aEvent )
              {
                  if( aEvent.GetKeyCode() == WXK_ESCAPE )
                      EndModal( wxID_CANCEL );
                  else
                      aEvent.Skip();
              } );
    }

private:
    SNAP_TOGGLE_SETTINGS& m_settings;
};
} // namespace


void ShowSnapTogglePanel( wxWindow* aParent, SNAP_TOGGLE_SETTINGS& aSettings )
{
    SNAP_TOGGLE_PANEL panel( aParent, aSettings );
    panel.ShowModal();
}

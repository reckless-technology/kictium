/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2023 Ethan Chien <liangtie.qian@gmail.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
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

#pragma once

#include <memory>
#include <optional>
#include <wx/dataview.h>
#include <wx/event.h>
#include <wx/radiobut.h>
#include <wx/timer.h>
#include <kiface_base.h>
#include <confirm.h>
#include <pcb_edit_frame.h>
#include <pcbnew_settings.h>
#include <zones.h>
#include <zone_settings_bag.h>
#include <widgets/unit_binder.h>
#include <zone.h>
#include <board.h>
#include <trigo.h>
#include <eda_pattern_match.h>
#include <zone_pour_state.h>

#include <unordered_set>

#include "dialog_zone_manager_base.h"
#include "zone_pour_order.h"


class PANEL_ZONE_PROPERTIES;
class MODEL_ZONES_OVERVIEW;
class ZONE_PREVIEW_NOTEBOOK;
class ZONE_FILLER;
class COMMIT;
class ZONE_PREVIEW_CANVAS;
class PANEL_ZONE_OUTLINE_VERTICES;
class DRC_RULE_DOCUMENT;
class DRC_RULE_VIEW;

namespace POLYGON_POURS
{
enum class RULE_SCOPE;
}
enum class ZONE_INDEX_MOVEMENT;


class DIALOG_ZONE_MANAGER : public DIALOG_ZONE_MANAGER_BASE
{
public:
    DIALOG_ZONE_MANAGER( PCB_BASE_FRAME* aParent );
    ~DIALOG_ZONE_MANAGER() override;

    bool TransferDataToWindow() override;

    bool GetRepourOnClose() { return m_checkRepour->GetValue(); }

    const std::vector<ZONE*>& GetZonesToDelete() const { return m_zonesToDelete; }

    /// The pours New Polygon from... added to the board: OK commits them, Cancel takes them off it again
    const std::vector<ZONE*>& GetZonesToAdd() const { return m_zonesToAdd; }

protected:
    void OnZoneSelectionChanged( ZONE* aZone );
    void OnDataViewCtrlSelectionChanged( wxDataViewEvent& event ) override;
    void SelectZoneTableItem( wxDataViewItem const& aItem );
    void OnViewZonesOverviewOnLeftUp( wxMouseEvent& aEvent ) override;
    void onDialogResize( wxSizeEvent& event ) override;
    void OnOk( wxCommandEvent& aEvt ) override;

#if wxUSE_DRAG_AND_DROP
    void OnBeginDrag( wxDataViewEvent& aEvent );
    void OnDropPossible( wxDataViewEvent& aEvent );
    void OnDrop( wxDataViewEvent& aEvent );
#endif // wxUSE_DRAG_AND_DROP

    void OnZoneNameUpdate( wxCommandEvent& aEvent );
    void OnZoneNetUpdate( wxCommandEvent& aEvent );
    void OnZonesTableRowCountChange( wxCommandEvent& aEvent );
    void OnCheckBoxClicked( wxCommandEvent& aEvent );

    void MoveSelectedZonePriority( ZONE_INDEX_MOVEMENT aMove );

    void OnMoveTopClick( wxCommandEvent& aEvent ) override;
    void OnMoveUpClick( wxCommandEvent& aEvent ) override;
    void OnMoveDownClick( wxCommandEvent& aEvent ) override;
    void OnMoveBottomClick( wxCommandEvent& aEvent ) override;
    void OnDeleteClick( wxCommandEvent& aEvent ) override;

    /// The Repour... menu: Modified, Selected and Violating Polygons with their counts, and Force Repour All. The
    /// pours are filled at once, on the dialog's copies, and OK keeps those fills.
    void OnRepourMenuClick( wxCommandEvent& aEvent );
    void OnAutoAssignClick( wxCommandEvent& aEvent ) override;
    void OnFilterCtrlCancel( wxCommandEvent& aEvent ) override;
    void OnFilterCtrlSearch( wxCommandEvent& aEvent ) override;
    void OnFilterCtrlTextChange( wxCommandEvent& aEvent ) override;
    void OnFilterCtrlEnter( wxCommandEvent& aEvent ) override;
    void OnLayerFilterChanged( wxCommandEvent& aEvent ) override;
    void OnUpdateDisplayedZonesClick( wxCommandEvent& aEvent ) override;

    void PostProcessZoneViewSelChange( wxDataViewItem const& aItem );

    void OnTableChar( wxKeyEvent& event ) override;
    void OnTableCharHook( wxKeyEvent& event ) override;

private:
    void GenericProcessChar( wxKeyEvent& event );

    void OnIdle( wxIdleEvent& aEvent );
    void NavigateZoneSelection( int aDirection );
    void OnDialogCharHook( wxKeyEvent& aEvent );
    void SelectZoneOnCanvas( ZONE* aClone, PCB_LAYER_ID aLayer = UNDEFINED_LAYER );

    ZONE* GetOriginalZone( ZONE* aClone );

    /// The pour selected in the table, or null
    ZONE* selectedClone() const;

    /**
     * Make a change of the Shelving..., Locking... or Violations... menus, or of a check box of the table, to the
     * dialog's copies of \a aClones. It lands with OK, like every other edit here.
     */
    void changePours( const std::vector<ZONE*>& aClones, POLYGON_POURS::POUR_CHANGE aChange );

    /// Pop up a menu of two submenus under \a aButton, each with All Polygons and Selected Polygons
    void showChangeMenu( wxButton* aButton, const wxString& aDoTitle, POLYGON_POURS::POUR_CHANGE aDo,
                         const wxString& aUndoTitle, POLYGON_POURS::POUR_CHANGE aUndo );

    /// Fill the dialog's copies of \a aClones, poured around the other copies as they stand
    void repour( const std::vector<ZONE*>& aClones );

    /**
     * New Clearance Rule... and New Connect Style... (#298): a menu of the selected pour and its class, then the rule's
     * value. The rule is added to the design rules the dialog holds, which OK saves.
     */
    void showRuleMenu( wxButton* aButton, bool aIsClearance );
    void addRule( POLYGON_POURS::RULE_SCOPE aScope, bool aIsClearance );

    /// Polygon Class... (#298): put the selected pour in a class, or take it out of its class
    void showPourClassMenu();

    /// New Polygon from... (#298): Selected Polygon or Board Outline
    void showNewPourMenu();

    /// Auto Generate (#298): order the dialog's pours by outline area, as POLYGON_POURS::AutoGeneratedPriorities says
    void autoGeneratePourOrder();

    /// Animate Pour Order (#704): start choosing each row of the list in turn, or stop when it is running
    void togglePourOrderAnimation();

    /// Move Animate Pour Order on to the next row, or end it after the last or when the list changed under it
    void stepPourOrderAnimation();

    /// Stop Animate Pour Order where it is, leaving its row chosen
    void stopPourOrderAnimation();

    /// Choose row \a aRow of the list as a click does, for Animate Pour Order
    void showPourOrderRow( int aRow );

    /// Put \a aPour on the board as a new pour of the dialog, named uniquely, and select it in the list
    void addNewPour( std::unique_ptr<ZONE> aPour );

    /// Make the list again from the dialog's pours, keeping its filters, and select \a aClone's row (the first row
    /// when null or filtered out)
    void rebuildList( ZONE* aClone );

    /// The project's design rules, read when first asked for; the dialog's rules are added to this copy
    DRC_RULE_DOCUMENT& rulesDocument();

    /// A pour a rule names by its name has one: an unnamed pour is given a unique one, which lands with OK
    void nameForRules( ZONE* aClone );

    /// Save the rules added here, as the Design Rules dialog saves them, so DRC and the filler see them at once
    bool saveRules();

private:
    PCB_BASE_FRAME*                       m_pcbFrame;
    ZONE_SETTINGS_BAG                     m_zoneSettingsBag;
    PANEL_ZONE_PROPERTIES*                m_panelZoneProperties;
    wxObjectDataPtr<MODEL_ZONES_OVERVIEW> m_modelZonesOverview;
    ZONE_PREVIEW_NOTEBOOK*                m_zonePreviewNotebook;
    PANEL_ZONE_OUTLINE_VERTICES*          m_panelOutlineVertices = nullptr;
    std::optional<unsigned>               m_priorityDragIndex;
    std::unique_ptr<ZONE_FILLER>          m_filler;
    bool                                  m_isFillingZones;
    bool                                  m_zoneFillComplete;
    std::vector<ZONE*>                    m_zonesToDelete;
    std::vector<ZONE*>                    m_zonesToAdd;
    wxButton*                             m_btnRepour = nullptr;
    wxButton*                             m_btnShelving = nullptr;
    wxButton*                             m_btnLocking = nullptr;
    wxButton*                             m_btnViolations = nullptr;
    wxButton*                             m_btnClearanceRule = nullptr;
    wxButton*                             m_btnConnectStyle = nullptr;
    wxButton*                             m_btnPourClass = nullptr;
    wxButton*                             m_btnNewPour = nullptr;
    wxButton*                             m_btnAutoGenerate = nullptr;
    wxButton*                             m_btnAnimatePourOrder = nullptr;
    wxTimer                               m_pourOrderTimer;
    POLYGON_POURS::POUR_ORDER_ANIMATION   m_pourOrderAnimation;
    bool m_isSteppingPourOrder = false; ///< true while Animate Pour Order itself chooses a row
    bool m_isPourOrderHeld = false;     ///< true when each row waits for POUR_ORDER_STEP_KEY rather than the timer
    std::unique_ptr<DRC_RULE_DOCUMENT> m_rulesDocument; ///< null until a rule is first made here
    std::unique_ptr<DRC_RULE_VIEW>     m_rulesView;
    std::unordered_set<ZONE*>          m_repouredClones; ///< copies repoured here, whose fills OK keeps
    bool                               m_canvasSelectReady;
};

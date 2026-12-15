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
#ifndef DIALOG_UPDATE_FROM_PCB_LIBRARIES_H
#define DIALOG_UPDATE_FROM_PCB_LIBRARIES_H

#include <memory>
#include <vector>

#include <wx/collpane.h>

#include <dialog_shim.h>

#include "update_from_libraries_model.h"

class FOOTPRINT_PREVIEW_PANEL;
class PCB_BASE_FRAME;
class wxDataViewEvent;
class wxDataViewListCtrl;
class wxNotebook;
class wxSlider;
class wxStaticText;

namespace KIGFX
{
class VIEW_OVERLAY;
}

/**
 * Update From PCB Libraries (Altium's T L, after the Options): the parts list, each component against its library
 * footprint with Match and Update; the Difference Details of the chosen one, a tab for all layers and one per layer
 * that differs with its count; the differing primitives ("PCB: ..." and "Library: ...") beside a preview of both
 * copies with the differing areas lit as grid cells, as fine as Highlight Cell Density sets. Accept Changes ends the
 * dialog with wxID_APPLY, and the ticked rows are the ones to update.
 */
class DIALOG_UPDATE_FROM_PCB_LIBRARIES : public DIALOG_SHIM
{
public:
    DIALOG_UPDATE_FROM_PCB_LIBRARIES( PCB_BASE_FRAME* aFrame, std::vector<UPDATE_FROM_LIBRARIES_ROW> aRows );
    ~DIALOG_UPDATE_FROM_PCB_LIBRARIES() override;

    const std::vector<UPDATE_FROM_LIBRARIES_ROW>& GetRows() const { return m_rows; }

    /// Choose a row of the parts list, as a click does.
    void SelectRow( int aRow );

    /// Tick or untick Update on every row (Update All's menu).
    void SetAllUpdate( bool aIsUpdate );

private:
    void fillPartsList();
    void showDetails();
    void showPrimitives();
    void showHighlight();
    void writeReport();

    const UPDATE_FROM_LIBRARIES_ROW* currentRow() const;

    /// The layer the chosen tab shows; UNDEFINED_LAYER for All layers, and Pad Holes is the last tab.
    bool isOnChosenTab( const FOOTPRINT_DIFF_PRIMITIVE& aPrimitive ) const;

    PCB_BASE_FRAME*                        m_frame;
    std::vector<UPDATE_FROM_LIBRARIES_ROW> m_rows;
    int                                    m_currentRow;
    std::vector<PCB_LAYER_ID>              m_tabLayers;      ///< the layer of each tab after All layers
    bool                                   m_hasPadHolesTab; ///< the last tab is Pad Holes

    wxCollapsiblePane*                   m_partsPane;
    wxDataViewListCtrl*                  m_partsList;
    wxStaticText*                        m_detailsTitle;
    wxNotebook*                          m_layerTabs;
    wxDataViewListCtrl*                  m_primitiveList;
    wxSlider*                            m_densitySlider;
    FOOTPRINT_PREVIEW_PANEL*             m_preview;
    std::shared_ptr<KIGFX::VIEW_OVERLAY> m_highlight;
};

#endif // DIALOG_UPDATE_FROM_PCB_LIBRARIES_H

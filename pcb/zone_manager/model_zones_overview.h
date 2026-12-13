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
#include <utility>
#include <vector>
#include <wx/dataview.h>
#include <wx/event.h>
#include <wx/string.h>
#include <board.h>
#include <zone.h>
#include <zone_pour_state.h>
#include <zone_settings_bag.h>

#include <functional>

class PCB_BASE_FRAME;
class PCB_BASE_FRAME;
class MANAGED_ZONE;

wxDECLARE_EVENT( EVT_ZONES_OVERVIEW_COUNT_CHANGE, wxCommandEvent );

#define LAYER_BAR_WIDTH 16
#define LAYER_BAR_HEIGHT 16


enum class ZONE_INDEX_MOVEMENT
{
    MOVE_UP,
    MOVE_DOWN,
    MOVE_TO_TOP,
    MOVE_TO_BOTTOM
};


class MODEL_ZONES_OVERVIEW : public wxDataViewVirtualListModel
{
public:
    enum
    {
        NAME,
        NET,
        LAYERS,
        AREA,              ///< the area of the outline
        SHELVED,           ///< ticked for a shelved pour (hidden, unfilled); ticking it shelves the pour
        MODIFIED,          ///< ticked for a pour changed since it was poured, or not yet poured; read only
        LOCKED,            ///< ticked for a locked pour; ticking it locks the pour
        IGNORE_ONLINE_DRC, ///< ticked for a pour whose on-line DRC violations are ignored
        POUR_CLASS,        ///< the pour's class (Altium's Polygon Class), empty for none

        COL_COUNT
    };

    static std::map<int, wxString> GetColumnNames()
    {
        //NOTE - Build the column name dynamicly in case the display language changed
        const std::map<int, wxString> ColNames =
                std::map<int, wxString>{ std::make_pair( NAME, _( "Name" ) ),
                                         std::make_pair( NET, _( "Net" ) ),
                                         std::make_pair( LAYERS, _( "Layers" ) ),
                                         std::make_pair( AREA, _( "Area" ) ),
                                         std::make_pair( SHELVED, _( "Shelved" ) ),
                                         std::make_pair( MODIFIED, _( "Modified" ) ),
                                         std::make_pair( LOCKED, _( "Locked" ) ),
                                         std::make_pair( IGNORE_ONLINE_DRC, _( "Ignore On-Line DRC Violations" ) ),
                                         std::make_pair( POUR_CLASS, _( "Class" ) ) };
        return ColNames;
    }

    MODEL_ZONES_OVERVIEW( wxWindow* aParent, PCB_BASE_FRAME* aFrame, ZONE_SETTINGS_BAG& aZoneSettingsBag );

    ~MODEL_ZONES_OVERVIEW() override = default;

    /// True for the columns of check boxes
    static bool IsCheckColumn( int aColumn )
    {
        return aColumn == SHELVED || aColumn == MODIFIED || aColumn == LOCKED || aColumn == IGNORE_ONLINE_DRC;
    }

    /// Called when a check box of the table is ticked or cleared, with the pour and the change it asks for; the
    /// dialog makes the change, as its menus make theirs
    void SetOnCheck( std::function<void( ZONE*, POLYGON_POURS::POUR_CHANGE )> aOnCheck )
    {
        m_onCheck = std::move( aOnCheck );
    }

    void EnableFilterByName( bool aEnable );

    void EnableFilterByNet( bool aEnable );

    void SetLayerFilter( PCB_LAYER_ID aLayer );

    void GetValueByRow( wxVariant& aVariant, unsigned aRow, unsigned aCol ) const override;

    bool SetValueByRow( const wxVariant& aVariant, unsigned aRow, unsigned aCol ) override;

    // returns the number of rows
    unsigned int GetCount() const override;

    ZONE* GetZone( wxDataViewItem const& item ) const;

    wxDataViewItem GetItemByZone( ZONE* ) const;

    /**
     * @brief Move selected zone up/down
     *
     * @return std::optional<unsigned> the new index for selected one if success
     */
    std::optional<unsigned> MoveZoneIndex( unsigned aIndex, ZONE_INDEX_MOVEMENT aMovement );

    /**
     * @brief Swap two zone while drag && drop
     *
     * @return std::optional<unsigned>  the new index for the dragged one if success
     */
    std::optional<unsigned> SwapZonePriority( unsigned aDragIndex, unsigned aDropIndex );

    /**
     * @brief Filter the zones by the filter text
     *
     * @param aFilterText Sub text matching zone name, net name or layer name
     * @param aSelection Current selection
     * @return unsigned Selection after the filter is applied
     */
    wxDataViewItem ApplyFilter( wxString const& aFilterText, wxDataViewItem aSelection );

    /**
     * @brief Clear up the filter
     *
     * @param aSelection Current selection
     * @return unsigned
     */
    wxDataViewItem ClearFilter( wxDataViewItem aSelection );

private:
    void SortFilteredZones();

    void OnRowCountChange();

private:
    wxWindow*          m_parent;
    PCB_BASE_FRAME*    m_frame;
    ZONE_SETTINGS_BAG& m_zoneSettingsBag;
    std::vector<ZONE*> m_filteredZones;
    bool               m_sortByName;
    bool               m_sortByNet;
    PCB_LAYER_ID       m_layerFilter;

    std::function<void( ZONE*, POLYGON_POURS::POUR_CHANGE )> m_onCheck;
};

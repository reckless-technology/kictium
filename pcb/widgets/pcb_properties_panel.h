/*
 * This program source code file is part of KICAD, a free EDA CAD application.
 *
 * Copyright (C) 2020 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * @author Maciej Suminski <maciej.suminski@cern.ch>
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

#ifndef PCB_PROPERTIES_PANEL_H
#define PCB_PROPERTIES_PANEL_H

#include <widgets/properties_panel.h>
#include <widgets/placement_properties_session.h>

class SELECTION;
class BOARD;
class PCB_BASE_EDIT_FRAME;
class PROPERTY_MANAGER;
class PG_UNIT_EDITOR;
class PG_CHECKBOX_EDITOR;
class PG_RATIO_EDITOR;
class PG_NET_SELECTOR_EDITOR;
class PG_TRACK_WIDTH_EDITOR;
class PG_FPID_EDITOR;
class PG_URL_EDITOR;
class wxButton;

class PCB_PROPERTIES_PANEL : public PROPERTIES_PANEL, public PLACEMENT_PROPERTIES_HOST
{
public:
    PCB_PROPERTIES_PANEL( wxWindow* aParent, PCB_BASE_EDIT_FRAME* aFrame );

    virtual ~PCB_PROPERTIES_PANEL();

    void UpdateData() override;

    void AfterCommit() override;

    PCB_BASE_EDIT_FRAME* GetFrame() const { return m_frame; }

    /**
     * Show the rows \a aRows builds under \a aTitle in place of the board's own properties, while a placement is
     * paused (Altium's Tab, #298), with \a aTable below them when it is not empty (a pour's corners, #760). They show
     * while nothing is selected, built again at each refresh (#906).
     */
    void ShowPlacementProperties( const wxString& aTitle, PLACEMENT_ROWS aRows, DOCUMENT_TABLE aTable = {} ) override;

    /// Go back to the board's own properties.
    void HidePlacementProperties() override;

    /// True while the placement's properties are shown.
    bool IsShowingPlacementProperties() const { return static_cast<bool>( m_placementRows ); }

private:
    wxString       m_placementTitle;
    PLACEMENT_ROWS m_placementRows; ///< empty while no placement's properties are shown
    DOCUMENT_TABLE m_placementTable;

protected:
    /// The board's own properties, shown while nothing is selected in the board editor
    DOCUMENT_PROPERTIES documentProperties() override;
    wxString            documentTitle() override;
    DOCUMENT_TABLE      documentTable() override;

    /// A placement's labels are shown whole, with the values given the rest: a paused pour's labels are long
    bool doesFitLabelColumn() const override { return IsShowingPlacementProperties(); }

    void          rebuildProperties( const SELECTION& aSelection ) override;
    wxPGProperty* createPGProperty( const PROPERTY_BASE* aProperty ) const override;
    bool          getItemValue( EDA_ITEM* aItem, PROPERTY_BASE* aProperty, wxVariant& aValue ) override;

    PROPERTY_BASE* getPropertyFromEvent( const wxPropertyGridEvent& aEvent ) const;

    void valueChanging( wxPropertyGridEvent& aEvent ) override;
    void valueChanged( wxPropertyGridEvent& aEvent ) override;

    bool isKeyEditable( const wxPGProperty* aPGProp ) const override;
    bool isKeyNameInUse( const wxString& aName ) const override;
    void onKeyRenamed( const wxString& aOldName, const wxString& aNewName ) override;

    bool buildContextMenu( wxMenu& aMenu, wxPGProperty* aPGProp ) override;
    void onNewItemLeftBlank( const wxString& aKey ) override;

    void addBlankField();
    void addBlankCustomProperty();
    void removeField( const wxString& aName );
    void removeCustomProperty( const wxString& aName );
    void onContextMenu( wxCommandEvent& aEvent );

    void applyConfirmedScale( const wxString& aPropName, const wxVariant& aValue );

    /// Regenerates caches storing layer and net names
    void updateLists( const BOARD* aBoard );

    /**
     * Get the current selection from the selection tool.
     * If the selection is empty and we're in the footprint editor, returns the footprint instead.
     *
     * @param aFallbackSelection [out] local SELECTION object for fallback footprint selection
     * @return const SELECTION& reference to the selection (either real selection or fallback)
     */
    const SELECTION& getSelection( SELECTION& aFallbackSelection );

    /**
     * Get the front item of the current selection.
     * If the selection is empty and we're in the footprint editor, returns the footprint instead.
     *
     * @return EDA_ITEM* pointer to the front item, or nullptr if no selection
     */
    EDA_ITEM* getFrontItem();

    /**
     * Creates a new selection with any generator children removed that are part of a read only generator.
     *
     * @param aSelection the selection to filter
     */
    static SELECTION filterOutReadOnlyGenChildren( const SELECTION& aSelection );

protected:
    PCB_BASE_EDIT_FRAME*    m_frame;
    PROPERTY_MANAGER&       m_propMgr;
    PG_UNIT_EDITOR*         m_unitEditorInstance;
    PG_CHECKBOX_EDITOR*     m_checkboxEditorInstance;
    PG_RATIO_EDITOR*        m_ratioEditorInstance;
    PG_NET_SELECTOR_EDITOR* m_netSelectorEditorInstance;
    PG_TRACK_WIDTH_EDITOR*  m_trackWidthEditorInstance;
    PG_FPID_EDITOR*         m_fpEditorInstance;
    PG_URL_EDITOR*          m_urlEditorInstance;

    wxPGChoices m_nets;

    bool m_scaleConfirmPending;
};

#endif /* PCB_PROPERTIES_PANEL_H */

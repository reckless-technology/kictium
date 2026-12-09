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

#ifndef DIALOG_IPC_FOOTPRINT_WIZARD_H
#define DIALOG_IPC_FOOTPRINT_WIZARD_H

#include <vector>

#include <dialog_shim.h>

#include <ipc_land_pattern/ipc_land_pattern.h>
#include <ipc_land_pattern/ipc_wizard_model.h>

class IPC_PACKAGE_DIAGRAM;
class wxBoxSizer;
class wxButton;
class wxCheckBox;
class wxChoice;
class wxCommandEvent;
class wxListCtrl;
class wxListEvent;
class wxPanel;
class wxRadioBox;
class wxSimplebook;
class wxStaticText;
class wxTextCtrl;


/**
 * The IPC Compliant Footprint Wizard of Altium's footprint library editor (Tools > IPC Compliant Footprint Wizard),
 * five pages: a welcome, Select Component Type (a table of the families with a picture), the dimensions of the package
 * (a minimum and a maximum of each, beside a picture that says what each letter means), the density level and the
 * options, and a preview of the land pattern, which Finish accepts. The land pattern comes from the IPC-7351 model in
 * ipc_land_pattern.h.
 */
class DIALOG_IPC_FOOTPRINT_WIZARD : public DIALOG_SHIM
{
public:
    DIALOG_IPC_FOOTPRINT_WIZARD( wxWindow* aParent );

    /// The land pattern the wizard ended with, once ShowModal returned wxID_OK.
    const IPC7351::LAND_PATTERN& GetLandPattern() const { return m_pattern; }

    enum PAGE
    {
        PAGE_WELCOME,
        PAGE_COMPONENT_TYPE,
        PAGE_DIMENSIONS,
        PAGE_OPTIONS,
        PAGE_PREVIEW,
        PAGE_COUNT
    };

private:
    /// One toleranced value of the dimensions page: its fields and where the number goes.
    struct DIMENSION_ROW
    {
        IPC7351::TOLERANCED_VALUE* m_value = nullptr;
        wxString                   m_label;
        wxTextCtrl*                m_min = nullptr;
        wxTextCtrl*                m_max = nullptr;
    };

    wxPanel* makeWelcomePage();
    wxPanel* makeComponentTypePage();
    wxPanel* makeDimensionsPage();
    wxPanel* makeOptionsPage();
    wxPanel* makePreviewPage();

    void goToPage( int aPage );
    bool leavePage( int aPage, bool aValidate );
    void enterPage( int aPage );

    void        rebuildDimensions();
    void        addDimensionRow( const wxString& aLabel, IPC7351::TOLERANCED_VALUE* aValue, bool aRange = true );
    wxTextCtrl* addNumberField( const wxString& aLabel, double aValue );
    wxTextCtrl* addTextField( const wxString& aLabel, const wxString& aValue );
    bool        readNumber( wxTextCtrl* aField, double& aValue ) const;
    bool        transferDimensions( wxString& aError );
    void        showChipSize( int aIndex );

    void updateGoals();
    void updatePreview();

    void onNext( wxCommandEvent& aEvent );
    void onBack( wxCommandEvent& aEvent );
    void onFamilySelected( wxListEvent& aEvent );
    void onFamilyActivated( wxListEvent& aEvent );
    void onChipType( wxCommandEvent& aEvent );
    void onChipSize( wxCommandEvent& aEvent );
    void onDensityChanged( wxCommandEvent& aEvent );
    void onOptionChanged( wxCommandEvent& aEvent );
    void onNameTyped( wxCommandEvent& aEvent );
    void updateAutomaticName();

    int m_page = PAGE_WELCOME;

    IPC_WIZARD_MODEL      m_model;
    IPC7351::LAND_PATTERN m_pattern;

    wxSimplebook* m_book = nullptr;
    wxButton*     m_back = nullptr;
    wxButton*     m_next = nullptr;

    // Select Component Type
    wxListCtrl*          m_familyList = nullptr;
    IPC_PACKAGE_DIAGRAM* m_familyPicture = nullptr;

    // Dimensions
    wxBoxSizer*                m_dimensionsSizer = nullptr;
    IPC_PACKAGE_DIAGRAM*       m_dimensionsPicture = nullptr;
    wxStaticText*              m_dimensionsError = nullptr;
    wxPanel*                   m_dimensionFields = nullptr;
    std::vector<DIMENSION_ROW> m_rows;
    wxChoice*                  m_chipType = nullptr;
    wxChoice*                  m_chipSize = nullptr;
    wxTextCtrl*                m_imperialCode = nullptr;
    wxTextCtrl*                m_metricCode = nullptr;
    wxTextCtrl*                m_packageName = nullptr;
    wxTextCtrl*                m_pinsAcross = nullptr;
    wxTextCtrl*                m_pinsDown = nullptr;
    wxTextCtrl*                m_pitch = nullptr;
    wxCheckBox*                m_exposedPad = nullptr;
    wxTextCtrl*                m_exposedPadX = nullptr;
    wxTextCtrl*                m_exposedPadY = nullptr;

    // Options
    wxRadioBox*   m_density = nullptr;
    wxTextCtrl*   m_fabrication = nullptr;
    wxTextCtrl*   m_placement = nullptr;
    wxCheckBox*   m_overrideCourtyard = nullptr;
    wxTextCtrl*   m_courtyardExcess = nullptr;
    wxTextCtrl*   m_name = nullptr;
    bool          m_nameTyped = false; ///< the user has written the name: it is no longer the generated one
    wxStaticText* m_goals = nullptr;
    wxStaticText* m_optionsError = nullptr;

    // Preview
    IPC_PACKAGE_DIAGRAM* m_previewPicture = nullptr;
    wxStaticText*        m_previewText = nullptr;
};

#endif

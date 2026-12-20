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

#include "drc_rules_import.h"

#include <board.h>
#include <board_design_settings.h>
#include <dialogs/panel_setup_constraints.h>
#include <dialogs/panel_setup_mask_and_paste.h>

#include "drc_rule_document.h"


DRC_RULES_IMPORT_RESULT ImportRulesSettings( const BOARD& aFrom, BOARD_DESIGN_SETTINGS& aSettings,
                                             DRC_RULE_DOCUMENT& aDocument, const DRC_RULES_IMPORT_OPTIONS& aOptions )
{
    DRC_RULES_IMPORT_RESULT      result;
    const BOARD_DESIGN_SETTINGS& otherSettings = aFrom.GetDesignSettings();

    // The pages' own copies, so that an import takes exactly what the page shows and edits
    if( aOptions.doesImportBoardMinimums )
    {
        PANEL_SETUP_CONSTRAINTS::CopySettings( otherSettings, aSettings );
        result.isSettingsChanged = true;
    }

    if( aOptions.doesImportMaskAndPaste )
    {
        PANEL_SETUP_MASK_AND_PASTE::CopySettings( otherSettings, aSettings );
        result.isSettingsChanged = true;
    }

    if( aOptions.doesImportSeverities )
    {
        aSettings.m_DRCSeverities = otherSettings.m_DRCSeverities;
        result.isSettingsChanged = true;
    }

    if( aOptions.doesImportCustomRules )
    {
        aDocument.LoadFrom( aFrom.GetDesignRulesPath() );
        result.isRulesChanged = true;
    }

    return result;
}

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

#ifndef DRC_RULES_IMPORT_H
#define DRC_RULES_IMPORT_H

class BOARD;
class BOARD_DESIGN_SETTINGS;
class DRC_RULE_DOCUMENT;


/// Which of another board's settings the Design Rules dialog's import copies straight to this board (#852)
struct DRC_RULES_IMPORT_OPTIONS
{
    bool doesImportBoardMinimums = false; ///< The Board Minimums page's limits and defaults
    bool doesImportMaskAndPaste = false;  ///< The Solder Mask/Paste page's values
    bool doesImportSeverities = false;    ///< The violation severities
    bool doesImportCustomRules = false;   ///< The custom rules file, into the rules document
};


/// What an import changed
struct DRC_RULES_IMPORT_RESULT
{
    bool isSettingsChanged = false; ///< The board's design settings took something
    bool isRulesChanged = false;    ///< The rules document was loaded from the other board's rules file
};


/**
 * Copy the settings \a aOptions name from \a aFrom, another board, to \a aSettings, this board's design settings, and
 * its custom rules into \a aDocument. The settings that the Design Rules dialog's pages write only on OK (predefined
 * sizes, teardrops, tuning patterns) are not among them: the dialog imports those into its pages.
 */
DRC_RULES_IMPORT_RESULT ImportRulesSettings( const BOARD& aFrom, BOARD_DESIGN_SETTINGS& aSettings,
                                             DRC_RULE_DOCUMENT& aDocument, const DRC_RULES_IMPORT_OPTIONS& aOptions );

#endif // DRC_RULES_IMPORT_H

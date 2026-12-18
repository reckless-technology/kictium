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

#ifndef DRC_CONSTRAINT_SECTIONS_H
#define DRC_CONSTRAINT_SECTIONS_H

#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include <wx/string.h>

#include <board_design_settings.h>
#include <drc/drc_constraint_types.h>
#include <drc/rule_editor/drc_rule_editor_enums.h>
#include <drc/rule_editor/drc_rule_kinds.h>

struct DRC_RE_LOADED_PANEL_ENTRY;
class NETCLASS;
class NET_SETTINGS;
class UNITS_PROVIDER;


/// What a board default measures, which decides how its field is read and written
enum class CONSTRAINT_VALUE
{
    /// A distance in board units, shown in the user's units
    LENGTH,

    /// A plain number, which no change of units rescales
    COUNT
};


// MSVC sizes a member pointer by what it knows of the class, so BOARD_DESIGN_SETTINGS must be
// complete here or this struct has a different layout in different files
struct CONSTRAINT_DEFAULT_FIELD
{
    wxString label;
    int BOARD_DESIGN_SETTINGS::* member;
    wxString                     settingName;


    CONSTRAINT_VALUE value = CONSTRAINT_VALUE::LENGTH;
};


/// What a net class value does to a constraint, which is not always raise its minimum
enum class NETCLASS_CONSTRAINT_PART
{
    /// Raises the minimum, as a net class clearance does
    MINIMUM,

    /// Asks for a value without raising the minimum, as a net class track width does
    OPTIMUM
};


/**
 * One constraint of the rules editor: its board default, the net class values that apply to it, and the rules that
 * override it.
 */
struct CONSTRAINT_SECTION
{
    wxString                                             title;
    std::vector<CONSTRAINT_DEFAULT_FIELD>                defaults;
    std::optional<DRC_RULE_EDITOR_CONSTRAINT_NAME>       ruleType;
    std::function<std::optional<int>( const NETCLASS& )> netclassValue;

    /// The group this section's defaults are imported with.
    wxString settingsPage = wxEmptyString;

    /// What a net class value does to this constraint, where a class can set one.
    NETCLASS_CONSTRAINT_PART netclassPart = NETCLASS_CONSTRAINT_PART::MINIMUM;
};


/**
 * The table that ties each board default to the constraint, the net class values and the rules kind that also set it.
 *
 * The pages of limits and defaults read it to link to the rules that override a value (#768), and the Import Settings
 * groups are built from it. It holds no widget.
 */
class DRC_CONSTRAINT_SECTIONS
{
public:
    enum class FAMILY
    {
        CLEARANCE,
        TRACKS_AND_VIAS,
        HOLES,
        SILKSCREEN,
        SOLDER_MASK,
        HIGH_SPEED,
        FOOTPRINT_RULES
    };

    /// The sections of one family, in the order the rules tree shows them
    static std::vector<CONSTRAINT_SECTION> SectionsFor( FAMILY aFamily );

    /// Whether rules can set a value other than this board default, and the DRC constraint that does it
    static bool RulesCanOverride( const wxString& aSetting, DRC_CONSTRAINT_T* aConstraint );

    /**
     * The kind of rule that also edits a board default, whose node in the rules tree is the page to open, or nothing
     * where no kind edits it.
     */
    static std::optional<DRC_RULE_KIND_ID> KindEditingDefault( const wxString& aSetting );

    /// The kind whose node in the rules tree lists the rules of this type, or nothing when none does
    static std::optional<DRC_RULE_KIND_ID> KindFor( DRC_RULE_EDITOR_CONSTRAINT_NAME aType );

    /// The net class values set for a constraint, grouped by value so equal classes list together.
    static std::map<int, std::vector<wxString>> NetclassValuesFor( const wxString&     aSetting,
                                                                   const NET_SETTINGS& aNetSettings );

    /**
     * Every board default a rule page edits, each with the group it is imported with.
     *
     * A default is written by the page that edits it, so an import has to reach the board
     * itself for a page that was never opened.
     */
    static std::vector<std::pair<wxString, CONSTRAINT_DEFAULT_FIELD>> EditedDefaults();

    /// The constraint a rule sets, written the way the rule table shows it
    static wxString ConstraintText( const DRC_RE_LOADED_PANEL_ENTRY& aEntry, DRC_RULE_EDITOR_CONSTRAINT_NAME aType,
                                    UNITS_PROVIDER* aUnits );

private:
    /// The section whose board defaults include a setting, where one holds it
    static std::optional<CONSTRAINT_SECTION> sectionForSetting( const wxString& aSetting );

    /// Rule text with every number shown in the user's units
    static wxString inUserUnits( const wxString& aClause, UNITS_PROVIDER* aUnits );
};

#endif // DRC_CONSTRAINT_SECTIONS_H

/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

#pragma once

#include <vector>

#include <dialog_shim.h>


/**
 * The box a measuring command shows when it has a result (issue 302): a title, the lines of the result and OK. The
 * measuring commands repeat, so the box is the only thing between one measurement and the next prompt.
 */
class DIALOG_MEASURE_RESULT : public DIALOG_SHIM
{
public:
    DIALOG_MEASURE_RESULT( wxWindow* aParent, const wxString& aTitle, const std::vector<wxString>& aLines );

    /// The text the box says, one row per line
    const wxString& GetText() const { return m_text; }

private:
    wxString m_text;
};

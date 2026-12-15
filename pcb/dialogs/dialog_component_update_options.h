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
#ifndef DIALOG_COMPONENT_UPDATE_OPTIONS_H
#define DIALOG_COMPONENT_UPDATE_OPTIONS_H

#include <dialog_shim.h>

#include "update_from_libraries_apply.h"

class wxCheckBox;

/**
 * Component(s) Update Options, which Update From PCB Libraries' change order asks before Execute Changes: the
 * primitives and attributes an update replaces, every one ticked as Altium opens it.
 */
class DIALOG_COMPONENT_UPDATE_OPTIONS : public DIALOG_SHIM
{
public:
    DIALOG_COMPONENT_UPDATE_OPTIONS( wxWindow* aParent );

    FOOTPRINT_UPDATE_OPTIONS GetOptions() const;

private:
    wxCheckBox* m_text;
    wxCheckBox* m_silkscreen;
    wxCheckBox* m_mechanical;
    wxCheckBox* m_otherLayers;
    wxCheckBox* m_solderMask;
    wxCheckBox* m_pasteMask;
    wxCheckBox* m_thermalRelief;
};

#endif // DIALOG_COMPONENT_UPDATE_OPTIONS_H

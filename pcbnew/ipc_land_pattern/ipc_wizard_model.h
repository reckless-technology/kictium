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

#ifndef IPC_WIZARD_MODEL_H
#define IPC_WIZARD_MODEL_H

#include <string>
#include <vector>

#include "ipc_land_pattern.h"

/**
 * What the pages of the IPC Compliant Footprint Wizard edit, with no window: the family, its toleranced dimensions,
 * the density level and the options. The dialog fills it in and the unit tests do the same; Build() is what the last
 * page previews and the finish adds to the library.
 */
struct IPC_WIZARD_MODEL
{
    IPC7351::PACKAGE_FAMILY m_family = IPC7351::PACKAGE_FAMILY::CHIP;

    IPC7351::CHIP_SPEC    m_chip;
    IPC7351::LEADED_SPEC  m_leaded;

    IPC7351::LAND_PATTERN_OPTIONS m_options;

    /// The footprint's name when the user has chosen one; empty for the one the land pattern generates.
    std::string m_nameOverride;

    /// The defaults of a family: a 0603 resistor, an 8-pin 3.9 mm SOIC, a 32-pin 5 mm QFN, a 48-pin 7 mm LQFP.
    static IPC_WIZARD_MODEL ForFamily( IPC7351::PACKAGE_FAMILY aFamily );

    /// What is wrong with the dimensions, one sentence each; empty when the model can be built.
    std::vector<std::string> Validate() const;

    /// The land pattern, with the name chosen if there is one. Only meaningful when Validate() is empty.
    IPC7351::LAND_PATTERN Build() const;
};

/// A row of the "Select Component Type" page.
struct IPC_WIZARD_FAMILY
{
    IPC7351::PACKAGE_FAMILY m_family;
    std::string             m_name;
    std::string             m_description;
    std::string             m_packages;
};

/// The component types of the wizard, in the order of the page.
const std::vector<IPC_WIZARD_FAMILY>& IpcWizardFamilies();

#endif

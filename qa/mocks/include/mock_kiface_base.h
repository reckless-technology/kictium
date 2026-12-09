/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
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

#include <qa_utils/mock_utils.h>

#include <kiface_base.h>
#include <config.h>

MOCK_BASE_CLASS( MOCK_KIFACE_BASE, KIFACE_BASE )
{
    MOCK_KIFACE_BASE() :
            KIFACE_BASE( "common_test", KIWAY::KIWAY_FACE_COUNT ){};
    virtual ~MOCK_KIFACE_BASE(){};

    KI_MOCK_METHOD_OVERRIDE( OnKifaceStart, 3, bool( PGM_BASE*, int, KIWAY* ) );
    KI_MOCK_METHOD_OVERRIDE( OnKifaceEnd, 0, void() );
    KI_MOCK_METHOD_OVERRIDE( CreateKiWindow, 4, wxWindow * (wxWindow*, int, KIWAY*, int) );
    KI_MOCK_METHOD_OVERRIDE( IfaceOrAddress, 1, void*(int) );
};

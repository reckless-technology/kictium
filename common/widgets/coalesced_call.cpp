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
#include <widgets/coalesced_call.h>

#include <utility>


COALESCED_CALL::COALESCED_CALL( SCHEDULER aSchedule, std::function<bool()> aIsCanceled, std::function<void()> aRun ) :
        m_schedule( std::move( aSchedule ) ),
        m_isCanceled( std::move( aIsCanceled ) ),
        m_run( std::move( aRun ) ),
        m_isPending( false )
{
}


void COALESCED_CALL::Request()
{
    if( m_isPending )
        return;

    m_isPending = true;

    m_schedule(
            [this]()
            {
                // Cleared first, so that a run which changes the model again asks for a run of its own
                m_isPending = false;

                if( m_isCanceled && m_isCanceled() )
                    return;

                m_run();
            } );
}

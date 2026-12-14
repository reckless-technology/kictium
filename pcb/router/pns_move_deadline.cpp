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

#include "pns_move_deadline.h"

#include <wx/debug.h>

namespace PNS
{

namespace
{
    /// The deadline of the router step in progress on this thread, or null between steps.
    thread_local MOVE_DEADLINE* currentDeadline = nullptr;
} // namespace


MOVE_DEADLINE::SCOPE::SCOPE( MOVE_DEADLINE& aDeadline, int aBudgetMilliseconds ) :
        m_isOutermost( currentDeadline == nullptr )
{
    if( !m_isOutermost )
        return;

    wxASSERT_MSG( !aDeadline.m_isSuspended, wxT( "a suspended step's deadline cannot start another step" ) );

    aDeadline.m_suspendedTime = CLOCK::duration::zero();
    aDeadline.m_isSuspended = false;
    aDeadline.m_deadline = aDeadline.activeNow() + std::chrono::milliseconds( aBudgetMilliseconds );
    aDeadline.m_wasReached = false;
    aDeadline.m_isRunning = true;
    currentDeadline = &aDeadline;
}


MOVE_DEADLINE::SCOPE::~SCOPE()
{
    if( !m_isOutermost )
        return;

    currentDeadline->m_isRunning = false;
    currentDeadline = nullptr;
}


bool MOVE_DEADLINE::IsExpired() const
{
    if( !m_isRunning )
        return false;

    if( m_wasReached )
        return true;

    m_wasReached = activeNow() >= m_deadline;
    return m_wasReached;
}


bool MOVE_DEADLINE::IsCurrentExpired()
{
    return currentDeadline != nullptr && currentDeadline->IsExpired();
}


MOVE_DEADLINE::CLOCK::time_point MOVE_DEADLINE::StepNow()
{
    return currentDeadline != nullptr ? currentDeadline->activeNow() : CLOCK::now();
}


void MOVE_DEADLINE::Suspend()
{
    wxCHECK_RET( m_isRunning && !m_isSuspended && currentDeadline == this,
                 wxT( "Suspend() needs the step in progress on this thread" ) );

    m_suspendedSince = CLOCK::now();
    m_isSuspended = true;
    currentDeadline = nullptr;
}


void MOVE_DEADLINE::Resume()
{
    wxCHECK_RET( m_isSuspended && currentDeadline == nullptr, wxT( "Resume() needs a suspended step and no other" ) );

    m_suspendedTime += CLOCK::now() - m_suspendedSince;
    m_isSuspended = false;
    currentDeadline = this;
}

} // namespace PNS

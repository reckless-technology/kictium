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
#ifndef COALESCED_CALL_H
#define COALESCED_CALL_H

#include <functional>

/**
 * A call run later, once however often it is asked for before it runs: how an editor's panels follow the editor
 * (#839). A change asks for the follow; the follow runs once the event that made the change has returned, when the
 * editor's model holds the change, and several changes in one event make one follow.
 *
 * The owner gives the scheduler, normally its frame's CallAfter, whose pending calls are dropped with the frame, so
 * the owner and this object are alive when the call runs; and the test of whether the run is still wanted, normally
 * that the frame is not closing. Neither needs an event loop, so a test can run the scheduled call itself.
 */
class COALESCED_CALL
{
public:
    using SCHEDULER = std::function<void( std::function<void()> )>;

    /**
     * @param aSchedule runs the function it is given later, once.
     * @param aIsCanceled is asked when the call is due; true skips the run. Null never skips.
     * @param aRun is what runs.
     */
    COALESCED_CALL( SCHEDULER aSchedule, std::function<bool()> aIsCanceled, std::function<void()> aRun );

    /// Have the call run later, unless a run is already waiting, which the request joins.
    void Request();

    /// True from a request until the run it scheduled is due.
    bool IsPending() const { return m_isPending; }

private:
    SCHEDULER             m_schedule;
    std::function<bool()> m_isCanceled;
    std::function<void()> m_run;
    bool                  m_isPending;
};

#endif // COALESCED_CALL_H

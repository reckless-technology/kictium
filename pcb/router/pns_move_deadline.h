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

#ifndef PNS_MOVE_DEADLINE_H
#define PNS_MOVE_DEADLINE_H

#include <chrono>

namespace PNS
{

/**
 * The time one step of the interactive router may take: a mouse move, or a click, key or change of size that routes
 * again. The budget is the routing setting `shove_time_limit` (1 s by default), and it covers the whole step: the walk
 * around the solids before a shove and its optimizer, the shove, the walk around the router falls back to when the
 * shove fails, and the optimizer passes after them all read this one deadline.
 *
 * A stage that finds the deadline passed ends as it ends at its own limit:
 *  - a shove stops as when it runs out of iterations, and leaves the world as it was;
 *  - a walk around stops as at its iteration limit, with the path it has walked (in the middle of a cluster, with the
 *    hulls it has walked round);
 *  - assembling a cluster of obstacles stops with the cluster as far as it has grown, and the walk round it stops too;
 *  - an optimizer pass stops with the line as far as it has improved it, and every change it kept was checked against
 *    the world.
 * So a step that runs out of time returns the best result its stages had when it did, never an illegal one, and a step
 * that finishes inside the budget is not changed at all: no stage looks at the clock but to stop.
 *
 * The router starts a deadline when a step starts (ROUTER::Move and its other entry points) and ends it when the step
 * returns. The stages find it through IsCurrentExpired(): a router runs on one thread, and a step runs to its end
 * before the next starts, so the step in progress on this thread is the one the stage belongs to.
 *
 * The deadline, and every other time limit inside a step, counts the step's active time: StepNow() is a clock that
 * stops while the step is suspended (Suspend() and Resume()). A step spread over several frames then reaches each
 * limit after the same work as a step run in one piece (#628). A step that is never suspended reads the steady clock.
 */
class MOVE_DEADLINE
{
public:
    using CLOCK = std::chrono::steady_clock;

    /**
     * Makes @a aDeadline the deadline of the step in progress on this thread, @a aBudgetMilliseconds from now, for as
     * long as the scope lives. A step started inside another (ROUTER::Finish calls ROUTER::Move) is part of it: its
     * scope changes nothing, and the outer step's deadline holds.
     */
    class SCOPE
    {
    public:
        SCOPE( MOVE_DEADLINE& aDeadline, int aBudgetMilliseconds );
        ~SCOPE();

        SCOPE( const SCOPE& ) = delete;
        SCOPE& operator=( const SCOPE& ) = delete;

    private:
        bool m_isOutermost;
    };

    /// True when this deadline is running and has passed. Notes that it was reached, for WasReached().
    bool IsExpired() const;

    /// True when a stage of the last step found its deadline passed. Kept after the step ends, until the next starts.
    bool WasReached() const { return m_wasReached; }

    /// True when the step in progress on this thread has run out of time; false when no step is in progress.
    static bool IsCurrentExpired();

    /**
     * The step clock: the steady clock less the time the step in progress on this thread has spent suspended, or the
     * steady clock when no step is in progress. A time limit inside a step measures from and to this clock.
     */
    static CLOCK::time_point StepNow();

    /**
     * Stops the clock of this deadline, the one of the step in progress on this thread, while the step is suspended.
     * Until Resume(), no step is in progress on this thread: code that runs meanwhile finds no deadline.
     */
    void Suspend();

    /// Makes this deadline the step in progress on this thread again, its clock running from where Suspend() stopped.
    void Resume();

private:
    /// The time on this deadline's clock: the steady clock less the time its step has spent suspended
    CLOCK::time_point activeNow() const { return CLOCK::now() - m_suspendedTime; }

    bool              m_isRunning = false;
    mutable bool      m_wasReached = false;
    bool              m_isSuspended = false;
    CLOCK::time_point m_deadline;
    CLOCK::duration   m_suspendedTime{};
    CLOCK::time_point m_suspendedSince;
};

} // namespace PNS

#endif // PNS_MOVE_DEADLINE_H

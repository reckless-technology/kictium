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

#ifndef DRC_TASK_WAIT_H
#define DRC_TASK_WAIT_H

#include <chrono>
#include <functional>
#include <future>
#include <vector>

#include <drc/drc_engine.h>
#include <thread_pool.h>

/// Empty, except in a test: a pool task which every wait adds to its caller's own, so that one can throw on purpose
inline std::function<void()> g_drcTaskProbeForTests;


/**
 * Wait for every task a step of the design rule check submitted, then rethrow the first exception one of them threw.
 *
 * Every wait on such tasks goes through here: a future which is only waited for loses what its task threw, and a loop
 * which counts the tasks that ended normally never ends once one has thrown (#1205).
 *
 * The exception is rethrown only once all the tasks have ended, since they hold the caller's locals.
 *
 * @param aWhileWaiting reports progress: called at once, and then every DRC_PROGRESS_INTERVAL_MS until the last task
 *                      has ended.
 */
template <typename T>
void WaitForDrcTasks( std::vector<std::future<T>>& aTasks, const std::function<void()>& aWhileWaiting = {} )
{
    std::future<void> probe;

    if( g_drcTaskProbeForTests )
        probe = GetKiCadThreadPool().submit_task( g_drcTaskProbeForTests );

    const std::chrono::milliseconds       interval( DRC_PROGRESS_INTERVAL_MS );
    std::chrono::steady_clock::time_point nextReport = std::chrono::steady_clock::now();

    for( const std::future<T>& task : aTasks )
    {
        // By the clock, not once for each task: there can be a task for each item of the board
        do
        {
            if( aWhileWaiting && std::chrono::steady_clock::now() >= nextReport )
            {
                aWhileWaiting();
                nextReport = std::chrono::steady_clock::now() + interval;
            }
        } while( task.wait_for( interval ) != std::future_status::ready );
    }

    if( probe.valid() )
        probe.wait();

    for( std::future<T>& task : aTasks )
        static_cast<void>( task.get() );

    if( probe.valid() )
        probe.get();
}

#endif // DRC_TASK_WAIT_H

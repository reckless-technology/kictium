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

#ifndef CONNECTIVITY_TASK_WAIT_H
#define CONNECTIVITY_TASK_WAIT_H

#include <functional>
#include <future>

#include <thread_pool.h>

/// Empty, except in a test: a pool task which every wait adds to its caller's own, so that one can throw on purpose
inline std::function<void()> g_connectivityTaskProbeForTests;

/// Empty, except in a test: called before each zone island is indexed, so that one island can fail on purpose
inline std::function<void()> g_connectivityIslandProbeForTests;


/**
 * Wait for every task a step of the connectivity code submitted, then rethrow the first exception one of them threw.
 *
 * Every wait on such tasks goes through here: a future which is only waited for loses what its task threw, and the
 * program then goes on with connections which are incomplete (#1210).  The exception is rethrown only once all the
 * tasks have ended, since they hold the caller's locals.
 *
 * @param aTasks the futures: a thread pool's multi_future, or a vector of std::future
 */
template <typename TASKS>
void WaitForConnectivityTasks( TASKS& aTasks )
{
    std::future<void> probe;

    if( g_connectivityTaskProbeForTests )
        probe = GetKiCadThreadPool().submit_task( g_connectivityTaskProbeForTests );

    for( auto& task : aTasks )
        task.wait();

    if( probe.valid() )
        probe.wait();

    for( auto& task : aTasks )
        static_cast<void>( task.get() );

    if( probe.valid() )
        probe.get();
}


/**
 * Wait for the tasks which may still be running, and drop what they threw: for a caller which is already unwinding.
 *
 * Not every future can be waited for there, since WaitForConnectivityTasks() has consumed those it read.
 */
template <typename TASKS>
void AbandonConnectivityTasks( TASKS& aTasks )
{
    for( auto& task : aTasks )
    {
        if( task.valid() )
            task.wait();
    }
}

#endif // CONNECTIVITY_TASK_WAIT_H

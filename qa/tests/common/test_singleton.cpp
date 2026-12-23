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

#include <optional>

#include <boost/test/unit_test.hpp>

#include <bs_thread_pool.hpp>
#include <singleton.h>
#include <thread_pool.h>


namespace
{

std::optional<BS::os_thread_priority> priorityInPool( BS::priority_thread_pool& aPool )
{
    return aPool
            .submit_task(
                    []()
                    {
                        return BS::this_thread::get_os_thread_priority();
                    } )
            .get();
}


std::optional<BS::os_thread_priority> priorityOfPoolMadeWith( POOL_PRIORITY aPriority )
{
    KICAD_SINGLETON singleton;
    singleton.Init( aPriority );

    return priorityInPool( *singleton.m_ThreadPool );
}

} // namespace


BOOST_AUTO_TEST_SUITE( Singleton )


/**
 * An editor's pool runs below its interface's thread.
 */
BOOST_AUTO_TEST_CASE( APoolThatYieldsRunsBelowNormal )
{
    BOOST_CHECK( priorityOfPoolMadeWith( POOL_PRIORITY::YIELDS_TO_INTERFACE ) == BS::os_thread_priority::below_normal );
}


BOOST_AUTO_TEST_CASE( ANormalPoolRunsAsItsProcessDoes )
{
    BOOST_CHECK( priorityOfPoolMadeWith( POOL_PRIORITY::NORMAL ) == BS::this_thread::get_os_thread_priority() );
}


/**
 * A headless process, as this one is, has no interface to yield to.  Its pool did yield, and beside 12 busy threads on
 * Windows an export through the api-server took over a minute instead of two seconds (#1046).
 */
BOOST_AUTO_TEST_CASE( AHeadlessProcessHasANormalPool )
{
    BOOST_CHECK( priorityInPool( GetKiCadThreadPool() ) == BS::this_thread::get_os_thread_priority() );
}


BOOST_AUTO_TEST_SUITE_END()

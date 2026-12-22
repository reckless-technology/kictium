/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2023 Jon Evans <jon@craftyjon.com>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef KICAD_KINNG_H
#define KICAD_KINNG_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>


/// Names one received request, unique within the process, so across servers and restarts too; 0 names none
using KINNG_REQUEST_ID = uint64_t;


/**
 * Receives requests one at a time on a thread of its own, and sends each one the reply made for it.
 */
class KINNG_REQUEST_SERVER
{
public:
    /// Called on the listener thread with each request, whose text lasts only as long as the call
    using REQUEST_CALLBACK = std::function<void( KINNG_REQUEST_ID aRequestId, const std::string& aRequest )>;

    KINNG_REQUEST_SERVER( const std::string& aSocketUrl );

    ~KINNG_REQUEST_SERVER();

    bool Start();

    void Stop();

    bool Running() const;

    void SetCallback( REQUEST_CALLBACK aFunc ) { m_callback = std::move( aFunc ); }

    /**
     * Answer a request, from any thread.  Only the first reply to the request being waited for is sent: a second one,
     * or one to a request the server has finished with, is dropped, so it can never answer the next request (#1041).
     */
    void Reply( KINNG_REQUEST_ID aRequestId, const std::string& aReply );

    const std::string& SocketPath() const { return m_socketUrl; }

private:
    void listenThread();

    std::thread m_thread;

    std::atomic<bool> m_shutdown;

    std::string m_socketUrl;

    REQUEST_CALLBACK m_callback;

    /// The request the listener waits to answer, 0 for none; guarded by m_mutex
    KINNG_REQUEST_ID m_awaitedRequest = 0;

    std::string m_pendingReply;

    /// Set by Reply(); an empty reply is valid, so emptiness cannot signal readiness
    bool m_hasReply = false;

    std::condition_variable m_replyReady;

    std::mutex m_mutex;
};

#endif //KICAD_KINNG_H

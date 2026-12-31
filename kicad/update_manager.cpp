/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2023 Mark Roszko <mark.roszko@gmail.com>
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

#include <update_manager.h>
#include <pgm_base.h>

#include <string>
#include <sstream>

#include "settings/settings_manager.h"
#include "settings/kicad_settings.h"
#include <notifications_manager.h>

#include <kicad_curl/kicad_curl.h>
#include <kicad_curl/kicad_curl_easy.h>
#include <progress_reporter.h>

#include <dialogs/dialog_update_notice.h>

#include <json_common.h>
#include <core/json_serializers.h>

#include <wx/log.h>
#include <wx/event.h>
#include <wx/filefn.h>
#include <wx/translation.h>
#include <wx/notifmsg.h>

#include <background_jobs_monitor.h>

#include <build_version.h>
#include <kictium_update_feed.h>
#include <trace_helpers.h>


/**
 * Read Kictium's own update feed.
 *
 * @return the HTTP status, or 0 if there was no answer (no network, a timeout, too large a file)
 */
static int fetchKictiumFeed( std::ostream* aOutput )
{
    KICAD_CURL_EASY curl;
    curl.SetHeader( "Accept", "application/json" );
    curl.SetOutputStream( aOutput );
    curl.SetURL( GetKictiumUpdateFeedUrl().ToUTF8().data() );
    curl.SetFollowRedirects( true );
    curl.SetTransferCallback(
            []( size_t dltotal, size_t dlnow, size_t, size_t )
            {
                // A feed is a few hundred bytes: anything large is not ours. Non zero return means abort.
                return dltotal > 20480 || dlnow > 20480;
            },
            250000L );
    curl.SetTimeout( 30L );

    int code = curl.Perform();

    if( code != CURLE_OK )
    {
        wxLogTrace( traceUpdateCheck, wxS( "The Kictium update feed could not be read: %s" ),
                    wxString( curl.GetErrorText( code ) ) );
        return 0;
    }

    return curl.GetResponseStatusCode();
}


UPDATE_MANAGER::UPDATE_MANAGER() :
        m_working( false )
{
}


UPDATE_MANAGER::~UPDATE_MANAGER()
{
    if( m_updateBackgroundJob && m_updateBackgroundJob->m_reporter )
        m_updateBackgroundJob->m_reporter->Cancel();

    if( m_updateTask.valid() )
        m_updateTask.wait();
}


int UPDATE_MANAGER::PostRequest( const wxString& aUrl, std::string aRequestBody, std::ostream* aOutput,
                                 PROGRESS_REPORTER* aReporter, const size_t aSizeLimit )
{
    bool size_exceeded = false;

    TRANSFER_CALLBACK callback =
            [&]( size_t dltotal, size_t dlnow, size_t ultotal [[maybe_unused]], size_t ulnow [[maybe_unused]] )
    {
        if( aSizeLimit > 0 && ( dltotal > aSizeLimit || dlnow > aSizeLimit ) )
        {
            size_exceeded = true;

            // Non zero return means abort.
            return true;
        }

        if( aReporter )
        {
            if( dltotal > 1000 )
            {
                aReporter->SetCurrentProgress( dlnow / (double) dltotal );
                aReporter->Report( wxString::Format( _( "Downloading %lld/%lld kB" ), dlnow / 1000, dltotal / 1000 ) );
            }
            else
            {
                if( aReporter )
                    aReporter->SetCurrentProgress( 0.0 );
            }

            return !aReporter->KeepRefreshing();
        }
        else
            return false;
    };

    KICAD_CURL_EASY curl;
    curl.SetHeader( "Accept", "application/json" );
    curl.SetHeader( "Content-Type", "application/json" );
    curl.SetHeader( "charset", "utf-8" );
    curl.SetOutputStream( aOutput );
    curl.SetURL( aUrl.ToUTF8().data() );
    curl.SetPostFields( aRequestBody );
    curl.SetFollowRedirects( true );
    curl.SetTransferCallback( callback, 250000L );
    curl.SetTimeout( 30L );

    int code = curl.Perform();

    if( aReporter && !aReporter->IsCancelled() )
        aReporter->SetCurrentProgress( 1.0 );

    if( code != CURLE_OK )
    {
        if( aReporter )
        {
            if( code == CURLE_ABORTED_BY_CALLBACK && size_exceeded )
                aReporter->Report( _( "Download is too large." ) );
            else if( code != CURLE_ABORTED_BY_CALLBACK )
                aReporter->Report( wxString( curl.GetErrorText( code ) ) );
        }

        return 0;
    }

    return curl.GetResponseStatusCode();
}


void UPDATE_MANAGER::CheckForUpdate( wxWindow* aNoticeParent )
{
    if( m_working.exchange( true ) )
        return;

    m_updateBackgroundJob = Pgm().GetBackgroundJobMonitor().Create( _( "Update Check" ) );

    auto update_check = [aNoticeParent, this]() -> void
    {
        std::shared_ptr<BACKGROUND_JOB_REPORTER> reporter = m_updateBackgroundJob->m_reporter;

        std::stringstream update_json_stream;

        // Kictium reads its own feed and compares against its own version. A missing feed, no network or a
        // malformed file says nothing to the user.
        reporter->SetNumPhases( 1 );
        reporter->Report( _( "Requesting update info" ) );

        int         httpStatus = fetchKictiumFeed( &update_json_stream );
        std::string runningVersion = GetKictiumVersion().ToStdString();

        std::optional<KICTIUM_FEED_RELEASE> release =
                FindKictiumUpdate( httpStatus, update_json_stream.str(), runningVersion );

        KICAD_SETTINGS* kictiumSettings = GetAppSettings<KICAD_SETTINGS>( "kicad" );

        if( release && !Pgm().m_Quitting && release->version != kictiumSettings->m_lastReceivedUpdate )
        {
            aNoticeParent->CallAfter(
                    [aNoticeParent, release]()
                    {
                        if( Pgm().m_Quitting )
                            return;

                        auto notice = new DIALOG_UPDATE_NOTICE( aNoticeParent, release->version, release->page,
                                                                release->page );

                        if( notice->ShowModal() != wxID_RETRY )
                        {
                            if( KICAD_SETTINGS* cfg = GetAppSettings<KICAD_SETTINGS>( "kicad" ) )
                                cfg->m_lastReceivedUpdate = release->version;
                        }
                    } );
        }

        kictiumSettings->m_lastUpdateCheckTime = wxDateTime::Now().FormatISOCombined();

        // The handle stays: the destructor reads it to cancel the reporter, and clearing it here would race that read
        Pgm().GetBackgroundJobMonitor().Remove( m_updateBackgroundJob );
        m_working = false;
    };

    // Never the shared compute pool: a firewall which drops packets holds this in connect() for the whole network
    // timeout, and everything which waits for a pool worker waits with it
    m_updateTask = std::async( std::launch::async, update_check );
}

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

#ifndef KICTIUM_UPDATE_FEED_H
#define KICTIUM_UPDATE_FEED_H

#include <kicommon.h>

#include <optional>
#include <string>
#include <vector>

#include <wx/string.h>

/**
 * The release a Kictium update feed names, in the house manifest format the other Reckless programs read: a JSON
 * object with "version" and "page", and optionally "released" and "summary".
 */
struct KICOMMON_API KICTIUM_FEED_RELEASE
{
    wxString version;  ///< MAJOR.MINOR or MAJOR.MINOR.BUILD
    wxString released; ///< the day it was published; may be empty
    wxString summary;  ///< a line on what it brings; may be empty
    wxString page;     ///< where to get it: a page on the Reckless website
};

/// The feed Kictium's update check reads.
KICOMMON_API wxString GetKictiumUpdateFeedUrl();

/// The only pages a feed may point the person at: the Reckless website, so a feed that is not ours cannot send them
/// elsewhere.
KICOMMON_API wxString GetKictiumTrustedPagePrefix();

/**
 * Split a version such as "1.0.57" or "1.0.57-untagged" into its numeric parts. Anything after a '-' or '+' is
 * ignored.
 *
 * @return the parts, or an empty vector if the text is not two or three dot-separated numbers
 */
KICOMMON_API std::vector<int> ParseKictiumVersion( const std::string& aVersion );

/**
 * Compare two Kictium versions numerically, a missing part counting as zero ("1.0" equals "1.0.0").
 *
 * @return negative if aLeft is older than aRight, zero if equal, positive if newer; zero too if either is malformed
 */
KICOMMON_API int CompareKictiumVersions( const std::string& aLeft, const std::string& aRight );

/**
 * Read a feed's answer. A missing feed (any HTTP status but 200), a body that is not a JSON object with a valid
 * version and a trusted page, all give nothing, and say why through wxLogTrace( traceUpdateCheck ).
 *
 * @param aHttpStatus the HTTP status, or 0 if there was no answer (no network)
 * @param aBody the response body
 */
KICOMMON_API std::optional<KICTIUM_FEED_RELEASE> ParseKictiumFeed( int aHttpStatus, const std::string& aBody );

/**
 * Decide whether a feed's answer names a release newer than the one running.
 *
 * @param aCurrentVersion the Kictium version running, not the KiCad base version
 * @return the newer release, or nothing if the feed is missing, malformed or not newer
 */
KICOMMON_API std::optional<KICTIUM_FEED_RELEASE> FindKictiumUpdate( int aHttpStatus, const std::string& aBody,
                                                                    const std::string& aCurrentVersion );

#endif // KICTIUM_UPDATE_FEED_H

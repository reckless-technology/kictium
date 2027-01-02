//
// This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
//
// Copyright Reckless Technology.
//
// This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
// License as published by the Free Software Foundation, version 3 of the License.
//
// This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
// warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
// details.
//
// You should have received a copy of the GNU General Public License along with this program.  If not, see
// <https://www.gnu.org/licenses/>.
//
// SPDX-License-Identifier: GPL-3.0-only
//
// Prints the number of windows of a size that a program's main window has, on screen and owned by the process given.
// Owners and bounds need no permission; titles would.
import CoreGraphics
import Foundation

func fail( _ message: String ) -> Never {
    FileHandle.standardError.write( "count_windows: \( message )\n".data( using: .utf8 )! )
    exit( 1 )
}

guard CommandLine.arguments.count == 2, let process = Int( CommandLine.arguments[1] ) else {
    fail( "a process number is needed" )
}

// nil where there is no window server to ask, as outside a logged-in session
guard let listed = CGWindowListCopyWindowInfo( [ .optionOnScreenOnly ], kCGNullWindowID ) else {
    let session = CGSessionCopyCurrentDictionary().map { "\( $0 )" } ?? "none"
    fail( "the system gives no list of windows; the window server session of this process: \( session )" )
}

guard let windows = listed as NSArray as? [NSDictionary] else {
    fail( "the list of windows is not a list of dictionaries" )
}

var count = 0

for window in windows {
    guard let owner = window[ kCGWindowOwnerPID as String ] as? NSNumber, owner.intValue == process,
          let bounds = window[ kCGWindowBounds as String ] as? NSDictionary,
          let width = bounds[ "Width" ] as? NSNumber, let height = bounds[ "Height" ] as? NSNumber else {
        continue
    }

    // the layer tells an ordinary window or dialog (0, or 8 for a modal panel) from a menu or a tool tip (far above)
    let layer = window[ kCGWindowLayer as String ] as? NSNumber
    FileHandle.standardError.write( "window \( width ) x \( height ), layer \( layer?.intValue ?? -1 )\n"
                                    .data( using: .utf8 )! )

    if width.doubleValue >= 600 && height.doubleValue >= 400 {
        count += 1
    }
}

print( count )

#!/usr/bin/env python3
#
# This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
# Copyright Reckless Technology.
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, version 3 of the License.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
#
# SPDX-License-Identifier: GPL-3.0-only
#
"""
Keep the product name out of user-facing strings.

Kictium is a build of KiCad under another name (docs/reckless/kictium-release.md, section 7.1, option (b)).  A
user-facing string that names the program must not spell the name out: it carries the token {product}, written
with the _PRODUCT() translation macro, which swaps in GetProductName() ("KiCad" or "Kictium") after the
translation lookup.  This script finds those strings, rewrites them, and rewrites every .po entry to match, so
the translations are kept.

A "user-facing string" is a string literal passed to _(), _HKI(), wxPLURAL() or _PRODUCT() in a C++ source or
header.  A mention of KiCad in one stays KiCad when it names something that really is KiCad's and not the program
in front of the user: a file format or file type ("KiCad symbol library files"), a version of the format ("an older
version of KiCad", "KiCad 10.0"), a stored name ("KiCad Font", "KiCad Default"), the KiCad API, KiCad's own web
sites and community, and "Non-KiCad".  Those rules are KEEP_AFTER, KEEP_BEFORE and KEEP_STRINGS below, and
docs/reckless/kictium-release.md section 3 is their authority.

Usage:
    product_names.py --check            exit 1 if a user-facing string names the product literally, or leaks
                                        the {product} token outside _PRODUCT() and _HKI(), or if a place that
                                        is not a string (the vendor name, the generator text in exported files,
                                        the HTTP user agent) says KiCad where it means the product
    product_names.py --list             print every mention and what would be done with it
    product_names.py --apply            rewrite the sources and the .po files in place (idempotent)

Run it from anywhere; it works on the git work tree that contains it.
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path( __file__ ).resolve().parents[2]

TOKEN = '{product}'
PRODUCT_MACRO = '_PRODUCT'
NAME = 'KiCad'

# Macros whose string arguments are user-facing text.
MACROS = ( '_', '_HKI', 'wxPLURAL', PRODUCT_MACRO )

# Where a mention is not scanned.
SKIP_PREFIXES = ( 'thirdparty/', 'translation/', 'build/', 'tools/reckless/', 'docs/', 'qa/' )
SKIP_FILES = ( 'include/i18n_utility.h', )
SOURCE_SUFFIXES = ( '.cpp', '.h', '.cc', '.hpp', '.mm' )

# A mention stays KiCad when the words after it are one of these (section 3: formats, libraries, stored names).
KEEP_AFTER = re.compile(
        r"""^(?:'s)?\s*(?:
              API | Font | font | Classic | Default | Layers? | layers? | format | formats | symbols? | footprints?
            | schematics? | s-expression | board | printed | project | projects | netlist | legacy | HTTP
            | database | jobset | design\s+(?:rules?|block) | Design\s+Block | librar\w+ | forum | users\s+group
            | website | documentation | online\s+help | on\s+the\s+web | package | settings | defaults | Gerber\s+file | stroke | files? | plugin
            | PCB\s+file | Board\s+Files? | Project\s+Destination | Compatibility | names?
            )\b""", re.X )

# A mention stays KiCad when the words before it are one of these.
KEEP_BEFORE = re.compile(
        r"""(?:
              [Nn]on[-\s] | [Oo]lder\s | [Nn]ewer\s | [Cc]urrent\s | [Ll]egacy\s | [Pp]revious\s
            | (?:older|newer|recent|previous|later|earlier)\s+versions?\s+of\s
            | [Dd]onate\s+to\s | [Bb]ased\s+on\s | involved\s+with\s | Started\s+(?:with|in)\s | Contribute\s+to\s | [Oo]fficial\s | settings\s+from\s
            | librarian | maintained\s+by\s+the\s | derived\s+from\s | thanks\s+to\s+the\s
            )$""", re.X )

# Whole strings whose mentions all stay KiCad, for the cases the two rules above cannot say. The bare name is a
# name, not a sentence: the KiCad file type of a library or design block, the KiCad-style behavior.
KEEP_STRINGS = re.compile(
        r"""^(?:
              KiCad
            | Manage\ downloadable\ packages\ from\ KiCad\ and\ 3rd\ party\ repositories
            )$""", re.X )

# Where KEEP_AFTER or KEEP_BEFORE would keep a mention that is the program, the exceptions say so.
PRODUCT_AFTER = re.compile( r"^\s*(?:instance|project\s+manager|version\s+(?:does|info)|files?\s+(?:are|is|was))" )


def git_files():
    """The C++ files to scan: the tracked ones, or all of them in a source archive that has no git history."""
    try:
        out = subprocess.run( [ 'git', 'ls-files', '-z' ], cwd = ROOT, check = True, capture_output = True ).stdout
        names = out.decode().split( '\0' )
    except ( OSError, subprocess.CalledProcessError ):
        names = [ str( p.relative_to( ROOT ) ) for p in ROOT.rglob( '*' ) if p.is_file() ]

    for name in sorted( names ):
        if name and name.endswith( SOURCE_SUFFIXES ) and not name.startswith( SKIP_PREFIXES ) \
                and name not in SKIP_FILES:
            yield name


def lex( src ):
    """Return [ (kind, start, end) ] for strings, identifiers and single punctuation; comments are skipped."""
    i, n, toks = 0, len( src ), []

    while i < n:
        c = src[i]

        if c.isspace():
            i += 1
        elif src.startswith( '//', i ):
            j = src.find( '\n', i )
            while j > 0 and src[j - 1] == '\\':
                j = src.find( '\n', j + 1 )
            i = n if j < 0 else j
        elif src.startswith( '/*', i ):
            j = src.find( '*/', i + 2 )
            i = n if j < 0 else j + 2
        elif c == '"':
            if toks and toks[-1][0] == 'id' and src[toks[-1][1]:toks[-1][2]].endswith( 'R' ) \
                    and toks[-1][2] == i:
                m = re.compile( r'"([^(\s]*)\(' ).match( src, i )
                j = src.find( ')' + m.group( 1 ) + '"', m.end() ) if m else -1
                end = n if j < 0 else j + len( m.group( 1 ) ) + 2
                toks.append( ( 'raw', i, end ) )
                i = end
                continue
            j = i + 1
            while j < n and src[j] != '"':
                j += 2 if src[j] == '\\' else 1
            toks.append( ( 'str', i, j + 1 ) )
            i = j + 1
        elif c == "'":
            m = re.compile( r"'(?:\\.[^']{0,3}|[^'\\\n])'" ).match( src, i )
            if m:
                i = m.end()
            else:
                toks.append( ( 'p', i, i + 1 ) )
                i += 1
        elif c.isalpha() or c == '_':
            j = i + 1
            while j < n and ( src[j].isalnum() or src[j] == '_' ):
                j += 1
            toks.append( ( 'id', i, j ) )
            i = j
        else:
            toks.append( ( 'p', i, i + 1 ) )
            i += 1

    return toks


def find_calls( src ):
    """Return [ dict( macro = ( start, end ), groups = [ [ ( start, end ) of each literal ] ] ) ]."""
    toks, calls, k = lex( src ), [], 0

    while k < len( toks ) - 2:
        kind, s, e = toks[k]
        if kind == 'id' and src[s:e] in MACROS and toks[k + 1][0] == 'p' and src[toks[k + 1][1]] == '(' \
                and not ( k > 0 and src[toks[k - 1][1]:toks[k - 1][2]] in ( '.', '>', ':', 'define' ) ):
            groups, j = [], k + 2

            while True:
                group = []
                while j < len( toks ) and toks[j][0] == 'str':
                    group.append( ( toks[j][1], toks[j][2] ) )
                    j += 1
                if group:
                    groups.append( group )
                if j < len( toks ) and toks[j][0] == 'p' and src[toks[j][1]] == ',' and src[s:e] == 'wxPLURAL' \
                        and len( groups ) < 2:
                    j += 1
                    continue
                break

            if groups:
                calls.append( dict( macro = ( s, e ), groups = groups ) )
            k = j
        else:
            k += 1

    return calls


def pieces( src, group ):
    """The raw (still escaped) text of each literal of a group, without its quotes."""
    return [ src[s + 1:e - 1] for s, e in group ]


def is_product( joined, start, end ):
    """True when the mention of KiCad at joined[start:end] names the program itself."""
    if KEEP_STRINGS.match( joined ):
        return False

    before, after = joined[:start], joined[end:]

    if re.match( r'\s*\d+(?:\.\d+)+', after ):
        return False

    if KEEP_BEFORE.search( before ) and not PRODUCT_AFTER.match( after ):
        return False

    if KEEP_AFTER.match( after ) and not PRODUCT_AFTER.match( after ):
        return False

    return True


def mentions( joined ):
    return [ ( m.start(), m.end(), is_product( joined, m.start(), m.end() ) ) for m in re.finditer( NAME, joined ) ]


def unescape( text ):
    """Undo C string escapes well enough to compare a source literal with a .po msgid."""
    table = { 'n': '\n', 't': '\t', '"': '"', '\\': '\\', "'": "'", 'r': '\r' }
    return re.sub( r'\\(.)', lambda m: table.get( m.group( 1 ), m.group( 0 ) ), text )


def scan( name ):
    """Return ( src, [ ( call, group index, joined, mentions ) ] ) for one file."""
    src = ( ROOT / name ).read_text( encoding = 'utf-8', errors = 'surrogateescape' )
    found = []
    for call in find_calls( src ):
        for gi, group in enumerate( call['groups'] ):
            joined = ''.join( pieces( src, group ) )
            found.append( ( call, gi, joined, mentions( joined ) ) )
    return src, found


def keeps_underscore_untranslated( src ):
    """True for a file whose last definition of _() leaves the text as it is, as the tool-action tables do
    (#define _(s) s): its strings are translated where they are read, and that place substitutes the token."""
    last = None
    for m in re.finditer( r'^[ \t]*#[ \t]*define[ \t]+_[ \t]*\([ \t]*(\w+)[ \t]*\)[ \t]*(.*)$', src, re.M ):
        last = m
    return last is not None and last.group( 2 ).strip().strip( '()' ).strip() == last.group( 1 )


def check_findings( files ):
    """Return a list of ( file, line, message ) problems."""
    problems = []
    for name in files:
        src, found = scan( name )
        for call, gi, joined, ments in found:
            macro = src[call['macro'][0]:call['macro'][1]]
            line = src.count( '\n', 0, call['macro'][0] ) + 1
            if any( product for _, _, product in ments ):
                problems.append( ( name, line, 'user-facing string names the product: "%s"' % joined[:70] ) )
            if TOKEN in joined and macro == '_' and not keeps_underscore_untranslated( src ):
                problems.append( ( name, line, '{product} token inside _(), use _PRODUCT(): "%s"' % joined[:70] ) )
    return problems


# Places that are not user-facing strings and still name the program (docs/reckless/kictium-release.md, decision 7).
# Exported files say "Kictium (based on KiCad <base>)" through GetGeneratorText() and GetGeneratorVersion(); the
# vendor name and the user agent come from GetProductName().  Each pattern is checked against every source file
# outside SKIP_PREFIXES.  The deliberate exceptions are listed where they are made, in the code.
SITE_PATTERNS = (
    ( r'SetVendorName\(\s*wxT\(\s*"KiCad"', 'the vendor name is GetProductName()' ),
    ( r'SetUserAgent\(\s*"Ki[Cc]ad', 'the HTTP user agent names GetProductName()' ),
    ( r'"KiCad/"', 'the HTTP user agent names GetProductName()' ),
    ( r'(?:Created|Printed|Generated) by KiCad', 'the generator text in an exported file is GetGeneratorText()' ),
    ( r'"KiCad EDA', 'the generator text in an exported file is GetGeneratorText()' ),
    ( r'"HDR KiCad', 'the generator text in an exported file is GetGeneratorText()' ),
    ( r'"software",\s*"KiCad|"vendor",\s*"KiCad|"source",\s*"KiCad"', 'the generator in an IPC-2581 file is GetProductName()' ),
    ( r'"KiCad (?:electronic|to STEP)|HAsciiString\( "Kicad"|author=\\"KiCad|/Producer \(KiCad|"KiCad %s"',
      'the generator in a STEP, IGES, glTF or PDF file is GetProductName() or GetGeneratorText()' ),
    ( r'GenerationSoftware,\s*Ki[Cc]ad', 'the generator vendor in a Gerber file is GetProductName()' ),
    ( r'"Vendor",\s*"KiCad"', 'the generator vendor in a Gerber job file is GetProductName()' ),
    ( r'USER \\"KiCad', 'the generator text in an exported file is GetGeneratorText()' ),
    ( r'(?:"|wxT\(\s*")KiCad "\s*(?:\+|<<)', 'the generator text in an exported file is GetGeneratorText()' ),
    ( r'<<\s*(?:wxT\(\s*)?"KiCad "', 'the generator text in an exported file is GetGeneratorText()' ),
)

# Files that may call GetBuildVersion() (the KiCad base build): the definition, the KiCad API's own version, the
# crash report's KiCad tag, and the About box (which pull request 231 owns).  Everywhere else a program says what it
# is through GetGeneratorText(), GetGeneratorVersion() or GetProductBuildVersion().
BUILD_VERSION_FILES = (
    'include/build_version.h', 'common/build_version.cpp', 'common/api/api_handler_common.cpp',
    'common/app_monitor.cpp', 'common/dialog_about/',
)


def check_sites( files ):
    """Return a list of ( file, line, message ) for the places that are not user-facing strings and name KiCad where
    they mean the product."""
    problems = []
    for name in files:
        if not name.endswith( SOURCE_SUFFIXES ) or name.startswith( SKIP_PREFIXES ) or name in SKIP_FILES:
            continue
        text = ( ROOT / name ).read_text( encoding = 'utf-8', errors = 'surrogateescape' )
        for number, line in enumerate( text.split( '\n' ), 1 ):
            code = line.strip()
            if code.startswith( ( '//', '*', '/*' ) ):
                continue
            for pattern, message in SITE_PATTERNS:
                if re.search( pattern, line ):
                    problems.append( ( name, number, message + ': ' + code[:70] ) )
            if re.search( r'\bGetBuildVersion\s*\(\s*\)', line ) and not name.startswith( BUILD_VERSION_FILES ):
                problems.append( ( name, number, 'GetBuildVersion() is the KiCad base build; use GetGeneratorText(), '
                                   'GetGeneratorVersion() or GetProductBuildVersion(): ' + code[:50] ) )
    return problems


def rewrite_source( name ):
    """Rewrite one file; return ( number of strings changed, set of rewritten msgids as raw escaped text )."""
    src, found = scan( name )
    edits, changed = [], {}

    for call, gi, joined, ments in found:
        product = [ ( s, e ) for s, e, p in ments if p ]
        if not product:
            continue

        group, cursor, spans = call['groups'][gi], 0, []
        for ( ls, le ) in group:
            length = le - ls - 2
            for s, e in product:
                if cursor <= s and e <= cursor + length:
                    spans.append( ( ls + 1 + s - cursor, ls + 1 + e - cursor ) )
            cursor += length

        if len( spans ) != len( product ):
            print( '%s: a mention of %s is split across literals, left alone: "%s"' % ( name, NAME, joined[:60] ),
                   file = sys.stderr )
            continue

        edits.extend( ( s, e, TOKEN ) for s, e in spans )
        changed_joined = joined
        for s, e in reversed( product ):
            changed_joined = changed_joined[:s] + TOKEN + changed_joined[e:]
        changed[unescape( joined )] = ( unescape( changed_joined ), [ p for _, _, p in ments ] )

        macro = src[call['macro'][0]:call['macro'][1]]
        if macro == '_' and not keeps_underscore_untranslated( src ):
            edits.append( ( call['macro'][0], call['macro'][1], PRODUCT_MACRO ) )

    if not edits:
        return 0, {}

    for s, e, text in sorted( edits, reverse = True ):
        src = src[:s] + text + src[e:]

    rewrite_markdown_source( name )

    src = add_include( src )
    ( ROOT / name ).write_text( src, encoding = 'utf-8', errors = 'surrogateescape' )
    return len( changed ), changed


def rewrite_markdown_source( name ):
    """A header made from a markdown file by cmake/BuildSteps/markdown2C.cmake (dialog_bom_help_md.h from
    dialog_bom_help.md) is rewritten with it, or the next build would write the old text back."""
    if not name.endswith( '_md.h' ):
        return

    md = ( ROOT / name ).with_name( Path( name ).name[:-len( '_md.h' )] + '.md' )
    if not md.exists():
        return

    text = md.read_text( encoding = 'utf-8' )
    for s, e, product in reversed( mentions( text ) ):
        if product:
            text = text[:s] + TOKEN + text[e:]
    md.write_text( text, encoding = 'utf-8' )


def top_level_includes( lines ):
    """Return ( index of the last #include outside any #if of the leading include block, or None, whether
    <i18n_utility.h> is among the top-level includes, indexes of its other mentions )."""
    depth, last, has, stray, in_comment = 0, None, False, [], False

    for index, line in enumerate( lines ):
        text = line.strip().lstrip( '\ufeff' )

        if in_comment:
            in_comment = '*/' not in text
            continue

        if text.startswith( '/*' ):
            in_comment = '*/' not in text
            continue

        if re.match( r'#\s*(if|ifdef|ifndef)\b', text ):
            depth += 1
        elif re.match( r'#\s*endif\b', text ):
            depth -= 1
        elif re.match( r'#\s*include\s*[<"]', text ):
            if re.match( r'#\s*include\s*[<"]i18n_utility\.h[>"]', text ):
                if depth == 0:
                    has = True
                else:
                    stray.append( index )
            if depth == 0:
                last = index
        elif text and not text.startswith( ( '//', '#', '*' ) ) and depth == 0:
            break

    return last, has, stray


def add_include( src ):
    """Make the file include <i18n_utility.h>, which defines _PRODUCT(), after the last #include of its leading
    include block that is not inside an #if."""
    lines = src.split( '\n' )
    last, has, stray = top_level_includes( lines )

    if has:
        return src

    if last is None:
        return src

    lines.insert( last + 1, '#include <i18n_utility.h>' )
    return '\n'.join( lines )


def po_unquote( lines ):
    return unescape( ''.join( re.match( r'\s*"(.*)"\s*$', l ).group( 1 ) for l in lines ) )


def po_quote( key, text ):
    """Write a keyword and its text as PO lines, wrapped like xgettext does: after each newline, and at 79 columns."""
    esc = text.replace( '\\', '\\\\' ).replace( '"', '\\"' ).replace( '\t', '\\t' )
    segments = [ seg + '\\n' for seg in esc.split( '\n' ) ]
    segments[-1] = segments[-1][:-2]
    lines = []

    for seg in segments:
        while len( seg ) > 77:
            cut = seg.rfind( ' ', 0, 77 )
            if cut <= 0:
                break
            lines.append( seg[:cut + 1] )
            seg = seg[cut + 1:]
        if seg or not lines:
            lines.append( seg )

    if len( lines ) == 1 and len( key ) + len( lines[0] ) + 3 <= 79:
        return [ '%s "%s"' % ( key, lines[0] ) ]
    return [ '%s ""' % key ] + [ '"%s"' % l for l in lines ]


def rewrite_po( path, changed ):
    """Rewrite the msgid and msgstr of every entry whose msgid is a rewritten string.  Returns ( entries, unmapped )."""
    lines = path.read_text( encoding = 'utf-8' ).split( '\n' )
    out, i, entries, unmapped = [], 0, 0, []

    while i < len( lines ):
        if not lines[i].startswith( 'msgid ' ):
            out.append( lines[i] )
            i += 1
            continue

        j = i + 1
        while j < len( lines ) and lines[j].startswith( '"' ):
            j += 1
        msgid_block = [ re.sub( r'^msgid\s+', '', lines[i] ) ] + lines[i + 1:j]
        msgid = po_unquote( msgid_block )

        k = j
        while k < len( lines ) and ( lines[k].startswith( 'msgid_plural' ) or lines[k].startswith( 'msgstr' )
                                     or lines[k].startswith( '"' ) ):
            k += 1
        body = lines[j:k]

        if msgid not in changed or any( l.startswith( 'msgid_plural' ) for l in body ):
            out.extend( lines[i:k] )
            i = k
            continue

        new_id, flags = changed[msgid]

        # An entry that a file other than a C++ source also uses (a .desktop.in or a metainfo file, which are not
        # rewritten) stays as it is for that file, and the rewritten entry is added beside it for the program.
        start = len( out )
        while start > 0 and out[start - 1].startswith( '#' ):
            start -= 1
        comments = out[start:]
        refs = [ ref for line in comments if line.startswith( '#:' ) for ref in line[2:].split() ]
        other = [ ref for ref in refs if not ref.rsplit( ':', 1 )[0].endswith( SOURCE_SUFFIXES ) ]
        if other:
            code = [ ref for ref in refs if ref not in other ]
            rest = [ line for line in comments if not line.startswith( '#:' ) ]
            out[start:] = [ '#: ' + ' '.join( other ) ] + rest + lines[i:k] + [ '' ] + \
                          ( [ '#: ' + ' '.join( code ) ] if code else [] ) + rest
        out.extend( po_quote( 'msgid', new_id ) )

        # The msgstr block: an optional continuation of the msgid block is already consumed, so body is msgstr.
        text = po_unquote( [ re.sub( r'^msgstr\s+', '', body[0] ) ] + body[1:] ) if body else ''
        target = text
        if text:
            found = [ m for m in re.finditer( NAME, text ) ]
            if len( found ) == len( flags ):
                for m, p in reversed( list( zip( found, flags ) ) ):
                    if p:
                        target = target[:m.start()] + TOKEN + target[m.end():]
            elif all( flags ):
                target = text.replace( NAME, TOKEN )
            else:
                unmapped.append( ( path.name, msgid[:60] ) )
        out.extend( po_quote( 'msgstr', target ) )
        entries += 1
        i = k

    path.write_text( '\n'.join( out ), encoding = 'utf-8' )
    return entries, unmapped


def main():
    parser = argparse.ArgumentParser( description = __doc__, formatter_class = argparse.RawDescriptionHelpFormatter )
    parser.add_argument( '--check', action = 'store_true' )
    parser.add_argument( '--list', action = 'store_true' )
    parser.add_argument( '--apply', action = 'store_true' )
    args = parser.parse_args()

    files = list( git_files() )

    if args.check or not ( args.list or args.apply ):
        problems = check_findings( files ) + check_sites( files )
        for name, line, message in problems:
            print( '%s:%d: %s' % ( name, line, message ) )
        if problems:
            print( '%d problem(s). Write the program name as {product} in _PRODUCT(), or, if the mention is '
                   'KiCad itself, add a rule to KEEP_* in tools/reckless/product_names.py.' % len( problems ) )
            return 1
        print( 'No user-facing string names the product literally.' )
        return 0

    if args.list:
        for name in files:
            src, found = scan( name )
            for call, gi, joined, ments in found:
                for s, e, product in ments:
                    line = src.count( '\n', 0, call['macro'][0] ) + 1
                    print( '%-8s %s:%d: %s' % ( 'PRODUCT' if product else 'keep', name, line, joined[:110] ) )
        return 0

    total, changed_all, strings = 0, {}, 0
    for name in files:
        count, changed = rewrite_source( name )
        if count:
            total += 1
            strings += count
            changed_all.update( changed )
    print( 'rewrote %d strings (%d distinct) in %d files' % ( strings, len( changed_all ), total ) )

    # Every file that uses _PRODUCT() includes what defines it, however it came to use it.
    for name in files:
        src = ( ROOT / name ).read_text( encoding = 'utf-8', errors = 'surrogateescape' )
        if PRODUCT_MACRO + '(' in src or PRODUCT_MACRO + ' (' in src:
            fixed = add_include( src )
            if fixed != src:
                ( ROOT / name ).write_text( fixed, encoding = 'utf-8', errors = 'surrogateescape' )

    po_total, unmapped = 0, []
    pofiles = sorted( ( ROOT / 'translation' / 'pofiles' ).glob( '*.po' ) )
    for path in pofiles:
        entries, bad = rewrite_po( path, changed_all )
        po_total += entries
        unmapped.extend( bad )
    print( 'rewrote %d .po entries in %d files' % ( po_total, len( pofiles ) ) )
    if unmapped:
        print( '%d translations in %d files keep the name KiCad, because their mentions do not line up with the '
               'English text:' % ( len( unmapped ), len( set( n for n, _ in unmapped ) ) ) )
        for name, msgid in unmapped:
            print( '    %s: %s' % ( name, msgid.replace( '\n', ' ' ) ) )
    return 0


if __name__ == '__main__':
    sys.exit( main() )

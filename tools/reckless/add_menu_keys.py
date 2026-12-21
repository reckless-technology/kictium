#!/usr/bin/env python3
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

"""Give the entries of a menu tree the keys their labels mark (#937).

A MENU_DEF entry's key is the entry's own (M::Item( 'R', _( "&Run" ), ... )), and the label's `&` has no say in it.
This script writes the letter a label marks in as the entry's key, which is how the trees got their keys from their
labels without any key changing:

    M::Item( _( "Zoom &Out" ), a )            ->  M::Item( 'O', _( "Zoom &Out" ), a )
    M::Submenu( _( "&File" ), { ... } )       ->  M::Submenu( 'F', _( "&File" ), { ... } )

It keys M::Item, M::CheckItem and M::Slot calls of two arguments and M::Submenu calls of a label and a child list,
whose label is one _( "..." ), wxS( "..." ) or wxT( "..." ) literal that marks a letter. The key is the marked letter
in upper case, as MENU_DEF::Mnemonic() reads it. Every call it leaves alone is reported with the reason: a label that
is not a literal or marks no letter, and the overloads that take a condition (right-click menus keep no keys); calls
already keyed are counted. Run clang-format on the files afterward.

Usage:
  add_menu_keys.py <file>...                   add the keys, in place, and report the calls left alone
  add_menu_keys.py --check <commit> <file>...  fail unless each file and its version at <commit>, their key arguments
                                               taken out of both, are the same but for formatting, and each key is the
                                               letter its label marks
  add_menu_keys.py --self-test                 check the parser and the rewrite against known cases
"""
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from check_format_only import canonical  # noqa: E402  (the same formatting-blind comparison as the reformat check)

FACTORY = re.compile(r"\b(?:M|MENU_DEF)::(Item|CheckItem|Submenu|Slot)\s*\(")
LABEL = re.compile(r'(?:_|wxS|wxT)\(\s*"((?:[^"\\\n]|\\.)*)"\s*\)')
KEY = re.compile(r"'((?:[^'\\\n]|\\.))'")
ESCAPES = {'\\"': '"', "\\'": "'", "\\\\": "\\", "\\t": "\t", "\\n": "\n"}


def literal_spans(text):
    """The spans of comments, string literals and character literals, whose contents are never code."""
    spans = []
    i = 0
    while i < len(text):
        if text.startswith("//", i):
            end = text.find("\n", i)
            end = len(text) if end < 0 else end
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            end = len(text) if end < 0 else end + 2
        elif text[i] == '"' and i > 0 and text[i - 1] == "R":
            delimiter = text[i + 1:text.index("(", i)]
            end = text.index(")" + delimiter + '"', i) + len(delimiter) + 2
        elif text[i] == '"' or (text[i] == "'" and not (i > 0 and text[i - 1].isalnum())):
            end = i + 1
            while end < len(text) and text[end] != text[i]:
                end += 2 if text[end] == "\\" else 1
            end += 1
        else:
            i += 1
            continue
        spans.append((i, end))
        i = end
    return spans


class Call:
    """One factory call: its name, where it starts and the spans of its arguments, whitespace trimmed."""

    def __init__(self, name, start, arguments, text):
        self.name = name
        self.start = start
        self.arguments = arguments
        self.argument_texts = [text[a:b] for a, b in arguments]

    def line(self, text):
        return text.count("\n", 0, self.start) + 1


def factory_calls(text):
    spans = literal_spans(text)
    inside = [False] * (len(text) + 1)
    for begin, end in spans:
        for i in range(begin, end):
            inside[i] = True
    calls = []
    for match in FACTORY.finditer(text):
        if inside[match.start()]:
            continue
        depth = 0
        arguments = []
        argument_start = match.end()
        i = match.end()
        while i < len(text):
            if inside[i]:
                i += 1
                continue
            character = text[i]
            if character in "([{":
                depth += 1
            elif character in ")]}":
                if depth == 0:
                    arguments.append((argument_start, i))
                    break
                depth -= 1
            elif character == "," and depth == 0:
                arguments.append((argument_start, i))
                argument_start = i + 1
            i += 1
        trimmed = []
        for begin, end in arguments:
            while begin < end and text[begin].isspace():
                begin += 1
            while end > begin and text[end - 1].isspace():
                end -= 1
            trimmed.append((begin, end))
        calls.append(Call(match.group(1), match.start(), trimmed, text))
    return calls


def unescape(literal):
    return re.sub(r"\\.", lambda m: ESCAPES.get(m.group(0), "\x00"), literal)


def marked_letter(label):
    """The letter a label marks, as MENU_DEF::Mnemonic() reads it: the first & that is not an escaped &&."""
    i = 0
    while i + 1 < len(label):
        if label[i] == "&":
            if label[i + 1] != "&":
                return label[i + 1].upper()
            i += 1
        i += 1
    return None


def key_literal(letter):
    return "'\\" + letter + "'" if letter in "'\\" else "'" + letter + "'"


def is_keyed(call):
    return len(call.arguments) == 3 and KEY.fullmatch(call.argument_texts[0]) is not None


def label_of(call, argument):
    """The label's text when the argument is one _( "..." ), wxS( "..." ) or wxT( "..." ) literal without unusual
    escapes, else None."""
    match = LABEL.fullmatch(call.argument_texts[argument])
    if match is None:
        return None
    label = unescape(match.group(1))
    return None if "\x00" in label else label


def reason_left_alone(call):
    """Why a call gets no key, or None when it takes one."""
    if is_keyed(call):
        return "already keyed"
    if call.name == "Submenu":
        if len(call.arguments) != 2 or not call.argument_texts[1].startswith("{"):
            return "the overload with a condition"
    elif call.name == "Slot":
        if len(call.arguments) != 2:
            return "not a slot of a label and a name"
    elif len(call.arguments) != 2:
        return "the overload with a condition"
    label = label_of(call, 0)
    if label is None:
        return "its label is not one literal"
    letter = marked_letter(label)
    if letter is None:
        return "its label marks no letter"
    if not letter.isascii() or not letter.isprintable():
        return "its label marks a letter that is not printable ASCII"
    return None


def add_keys(text):
    """The text with every call that takes a key given one, and (line, name, reason) for each call left alone."""
    insertions = []
    left_alone = []
    for call in factory_calls(text):
        reason = reason_left_alone(call)
        if reason is None:
            insertions.append((call.arguments[0][0], key_literal(marked_letter(label_of(call, 0))) + ", "))
        else:
            left_alone.append((call.line(text), call.name, reason))
    for position, inserted in sorted(insertions, reverse=True):
        text = text[:position] + inserted + text[position:]
    return text, len(insertions), left_alone


def remove_keys(text):
    """The text with every key argument taken out, and the problems: a key that is not the letter its label marks."""
    removals = []
    problems = []
    for call in factory_calls(text):
        if not is_keyed(call):
            continue
        key = unescape(KEY.fullmatch(call.argument_texts[0]).group(1))
        label = label_of(call, 1)
        if label is None:
            problems.append(f"line {call.line(text)}: {call.name}'s key {key} has no literal label to check it by")
        elif marked_letter(label) != key:
            problems.append(f"line {call.line(text)}: {call.name}'s key {key} is not the letter its label marks")
        removals.append((call.arguments[0][0], call.arguments[1][0]))
    for begin, end in sorted(removals, reverse=True):
        text = text[:begin] + text[end:]
    return text, len(removals), problems


def check(commit, paths):
    failures = 0
    for path in paths:
        old_text = subprocess.run(["git", "show", f"{commit}:{path}"], capture_output=True, check=True,
                                  text=True).stdout
        new_text = open(path, encoding="utf-8").read()
        stripped, key_count, problems = remove_keys(new_text)
        old_stripped, old_key_count, _ = remove_keys(old_text)
        for problem in problems:
            print(f"{path}: {problem}")
        is_same = canonical(stripped) == canonical(old_stripped)
        if not is_same:
            print(f"{path}: differs from {commit} by more than its key arguments and formatting")
        failures += len(problems) + (0 if is_same else 1)
        verdict = "the same as" if is_same else "NOT the same as"
        print(f"{path}: {key_count} keys ({old_key_count} at {commit}), {verdict} {commit} without them",
              file=sys.stderr)
    return 1 if failures else 0


def self_test():
    keyed = [
        ('M::Item( _( "&Run" ), A::run )', "M::Item( 'R', _( \"&Run\" ), A::run )"),
        ('M::CheckItem( _( "Zoom &out" ), A::z )', "M::CheckItem( 'O', _( \"Zoom &out\" ), A::z )"),
        ('M::Item( _( "A && &B" ), A::b )', "M::Item( 'B', _( \"A && &B\" ), A::b )"),
        ('MENU_DEF::Item( _( "Say \\"&Hi\\"" ), A::h )', "MENU_DEF::Item( 'H', _( \"Say \\\"&Hi\\\"\" ), A::h )"),
        ('M::Submenu(\n    _( "&File" ),\n    { M::Item( _( "&New" ), A::n ) } )',
         "M::Submenu(\n    'F', _( \"&File\" ),\n    { M::Item( 'N', _( \"&New\" ), A::n ) } )"),
        ('M::Item( _( "&New..." ), A::n ).When( []() { return f( a, b ); } )',
         "M::Item( 'N', _( \"&New...\" ), A::n ).When( []() { return f( a, b ); } )"),
        ('M::Item( _( "&Zoom In" ), A::c ).ByKey( A::i ).KeyOnly()',
         "M::Item( 'Z', _( \"&Zoom In\" ), A::c ).ByKey( A::i ).KeyOnly()"),
        ('M::Submenu( _( "&Edit" ), cond, { M::Item( _( "&Cut" ), A::cut ) } )',
         "M::Submenu( _( \"&Edit\" ), cond, { M::Item( 'C', _( \"&Cut\" ), A::cut ) } )"),
        ('M::Item( _( "&Run\\tF5" ), A::r )', "M::Item( 'R', _( \"&Run\\tF5\" ), A::r )"),
        ('M::Slot( _( "Open &Recent" ), SLOT::RECENT )', "M::Slot( 'R', _( \"Open &Recent\" ), SLOT::RECENT )"),
        ('M::Item( wxS( "&Wire" ), A::w )', "M::Item( 'W', wxS( \"&Wire\" ), A::w )"),
        ('M::Item( wxT( "Zoom &In" ), A::i )', "M::Item( 'I', wxT( \"Zoom &In\" ), A::i )"),
    ]
    unchanged = [
        ('M::Item( _( "&Cut" ), A::cut, cond )', "the overload with a condition"),
        ('M::Submenu( aLabel, { M::Separator() } )', "its label is not one"),
        ('M::Submenu( wxEmptyString, { file, edit } )', "its label is not one"),
        ('M::Item( _( "Save && close" ), A::s )', "its label marks no letter"),
        ('M::Item( _( "Plain" ), A::p )', "its label marks no letter"),
        ("M::Item( 'R', _( \"&Run\" ), A::r )", "already keyed"),
        ('M::Item( _( "&Run" ) + suffix, A::r )', "its label is not one"),
        ('M::Item( wxString( "&Run" ), A::r )', "its label is not one"),
        ('// M::Item( _( "&Run" ), A::r )\n', None),
        ('auto s = "M::Item( _( \\"&Run\\" ), A::r )";', None),
        ('M::Slot( _( "Quit" ), SLOT::QUIT )', "its label marks no letter"),
    ]
    failures = 0
    for old, expected in keyed:
        new, _, left_alone = add_keys(old)
        if new != expected or left_alone and "&Edit" not in old:
            print(f"keyed wrongly: {old!r} gave {new!r}, left alone {left_alone}")
            failures += 1
        stripped, _, problems = remove_keys(new)
        if stripped != old or problems:
            print(f"keys not taken out again: {new!r} gave {stripped!r}, {problems}")
            failures += 1
    for old, reason in unchanged:
        new, count, left_alone = add_keys(old)
        if reason is None:
            is_reason_reported = not left_alone
        else:
            is_reason_reported = any(reason in reported for _, _, reported in left_alone)
        if new != old or count or not is_reason_reported:
            print(f"should be left alone: {old!r} gave {new!r}, left alone {left_alone}")
            failures += 1
    for wrong in ["M::Item( 'Q', _( \"&Run\" ), A::r )", "M::Submenu( 'F', label, { } )"]:
        if not remove_keys(wrong)[2]:
            print(f"a key that is not the label's letter went unreported: {wrong!r}")
            failures += 1
    cases = len(keyed) * 2 + len(unchanged) + 2
    print(f"{cases} cases, {failures} failed", file=sys.stderr)
    return 1 if failures else 0


def main():
    arguments = sys.argv[1:]
    if arguments == ["--self-test"]:
        return self_test()
    if len(arguments) >= 3 and arguments[0] == "--check":
        return check(arguments[1], arguments[2:])
    if not arguments or arguments[0].startswith("-"):
        print(__doc__, file=sys.stderr)
        return 2
    for path in arguments:
        text = open(path, encoding="utf-8").read()
        new_text, key_count, left_alone = add_keys(text)
        if new_text != text:
            with open(path, "w", encoding="utf-8") as file:
                file.write(new_text)
        already_keyed = sum(1 for _, _, reason in left_alone if reason == "already keyed")
        print(f"{path}: {key_count} keys added, {already_keyed} already keyed", file=sys.stderr)
        for line, name, reason in left_alone:
            if reason != "already keyed":
                print(f"{path}:{line}: {name} left alone: {reason}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

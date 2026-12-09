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
"""Prove a reformat changed nothing but whitespace.

For each file, the old version (from git, at a given commit) and the new version (the working tree) are reduced to a
canonical form and compared:
- line continuations (backslash-newline) are removed, as the compiler does before tokenizing;
- whitespace outside string and character literals is removed (comments included: the config does not reflow them),
  except that whitespace between two characters that would otherwise join into one token is kept as one space;
- adjacent ordinary string literals are joined, since clang-format splits a long literal into adjacent pieces;
- a comment on the line of a closing brace, and any "// namespace X" comment, is dropped, since clang-format adds or
  rewrites the comment that ends a namespace (FixNamespaceComments);
- each run of consecutive using-declarations is sorted, since clang-format sorts them (SortUsingDeclarations).
Raw strings, character literals and digit separators are recognized so their contents are never touched.

Used to prove the whole-tree reformat (#567), and again whenever a tree is reformatted, such as an upstream tip before a
rebase onto it.

Usage:
  check_format_only.py <old-commit> [<new-commit>]   compare every changed C, C++ and Objective-C++ file between the two
                                                     commits (or the working tree); prints each differing file and
                                                     exits 1 if any differ
  check_format_only.py --self-test                   check the canonical form against known cases
"""
import re
import subprocess
import sys

# clang-format adds or corrects the comment after a namespace's closing brace (FixNamespaceComments): comments only
NAMESPACE_COMMENT = re.compile(r"^(//(end)?namespace[\w:]*|/\*(end)?namespace[\w:]*\*/)$")

STRING_PREFIXES = {"", "L", "u", "U", "u8"}

# a run of using-declarations (not using-directives, not alias declarations) in the canonical form
USING_RUN = re.compile(r"(?:(?<=[;{}> \x00/\"])|^)((?:using(?! ?namespace)[^;={}()]+;)+)")


def sort_using_runs(canonical_text):
    return USING_RUN.sub(lambda m: "".join(sorted(re.findall(r"using[^;]+;", m.group(1)))), canonical_text)


WORD_CHARACTERS = frozenset("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_'")

# Two operator characters that join into one token, or into the start of one, when nothing separates them. "=>" stands
# for "<=>" split as "<= >". Not ">>": "> >" closing two template argument lists and ">>" mean the same since C++11.
JOINING_PAIRS = frozenset([
    "++", "--", "<<", "<=", ">=", "==", "!=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "->", ".*",
    "::", "##", "//", "/*", "*/", "=>", "..",
])


def keeps_apart(previous, following):
    """True if whitespace between these two characters keeps two tokens from joining into one."""
    if previous in WORD_CHARACTERS and following in WORD_CHARACTERS:
        return True
    return previous + following in JOINING_PAIRS


def canonical(text):
    text = text.replace("\\\r\n", "").replace("\\\n", "")
    out = []          # pieces of canonical output
    i = 0
    n = len(text)
    pending_string = None   # (prefix, contents) of a string literal not yet emitted, for joining

    def flush():
        nonlocal pending_string
        if pending_string is not None:
            out.append(pending_string[0] + '"' + pending_string[1] + '"')
            pending_string = None

    def follows_closing_brace(pos):
        """True if the last character before pos that is not a space is a closing brace on the same line."""
        j = pos - 1
        while j >= 0 and text[j] in " \t":
            j -= 1
        return j >= 0 and text[j] == "}"

    def word_before(pos):
        j = pos
        while j > 0 and (text[j - 1].isalnum() or text[j - 1] == "_"):
            j -= 1
        return text[j:pos], j

    while i < n:
        c = text[i]
        if c in " \t\r\n\f\v":
            j = i
            while j < n and text[j] in " \t\r\n\f\v":
                j += 1
            # Whitespace that keeps two tokens apart is kept as one space: removed, "<= >" would read as "<=>" and
            # "100 '000'" as "100'000'"
            previous = out[-1][-1:] if out and pending_string is None else ""
            following = text[j:j + 1]
            if previous and following and keeps_apart(previous, following):
                out.append(" ")
            i = j
            continue
        if c == "/" and text.startswith("//", i):
            flush()
            j = text.find("\n", i)
            j = n if j < 0 else j
            comment = "".join(text[i:j].split())
            if not NAMESPACE_COMMENT.match(comment) and not follows_closing_brace(i):
                out.append(comment)
                out.append("\x00")  # a line comment ends at a newline: keep comment boundaries
            i = j
            continue
        if c == "/" and text.startswith("/*", i):
            flush()
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            comment = "".join(text[i:j].split())
            if not NAMESPACE_COMMENT.match(comment) and not follows_closing_brace(i):
                out.append(comment)
            i = j
            continue
        if c == '"':
            prefix, start = word_before(i)
            raw = prefix.endswith("R") and prefix[:-1] in STRING_PREFIXES
            if raw:
                # strip the prefix already emitted as an identifier
                flush_prefix(out, prefix)
                k = text.find("(", i)
                delimiter = text[i + 1:k]
                end = text.find(")" + delimiter + '"', k)
                end = n if end < 0 else end + len(delimiter) + 2
                flush()
                out.append(prefix + text[i:end])
                i = end
                continue
            if prefix not in STRING_PREFIXES:
                prefix = ""
            elif prefix:
                flush_prefix(out, prefix)
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            contents = text[i + 1:j]
            i = j + 1
            if pending_string is not None:
                pending_string = (pending_string[0] or prefix, pending_string[1] + contents)
            else:
                pending_string = (prefix, contents)
            continue
        if c == "'":
            prefix, start = word_before(i)
            in_number = prefix[:1].isdigit() or start > 0 and text[start - 1] == "."
            if prefix and prefix not in STRING_PREFIXES and in_number:
                # a digit separator such as 1'000
                flush()
                out.append(c)
                i += 1
                continue
            flush()
            j = i + 1
            while j < n and text[j] != "'":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
            continue
        flush()
        out.append(c)
        i += 1
    flush()
    return sort_using_runs("".join(out))


def flush_prefix(out, prefix):
    """The prefix of a string literal was emitted character by character; take it back off the output."""
    taken = ""
    while out and len(taken) < len(prefix):
        taken = out.pop() + taken
    if taken != prefix:
        out.append(taken)  # not a prefix after all (should not happen); leave the output as it was


SOURCE_SUFFIXES = (".c", ".cpp", ".h", ".hpp", ".m", ".mm")


def read_version(commit, path):
    if commit is None:
        return open(path, "rb").read()
    return subprocess.run(["git", "show", f"{commit}:{path}"], capture_output=True, check=True).stdout


def self_test():
    same = [
        ('int  x = "ab"\n  "cd"; // c\n', 'int x="abcd";//c\n'),
        ("char c='a'; int n=1'000;\n", "char c = 'a';\nint n = 1'000;\n"),
        ("#define M(a) \\\n  (a)\n", "#define M(a) (a)\n"),
        ("namespace A\n{\nint x;\n}\n", "namespace A\n{\nint x;\n} // namespace A\n"),
        ("} // A\n", "} // namespace A\n"),
        ("using B::y;\nusing A::x;\n", "using A::x;\nusing B::y;\n"),
        ('auto s = R"(a  b)";', 'auto s=R"(a  b)";'),
        ("std::map<int, std::vector<int> > m;", "std::map<int, std::vector<int>> m;"),
        ("x ? -1 : 1;", "x?-1:1;"),
        ("const T* > &a", "const T*>& a"),
    ]
    different = [
        ("x = y + 1;", "x = y - 1;"),
        ('f( "a b" );', 'f( "ab" );'),
        ("char c = ' ';", "char c = '';"),
        ('auto s = R"(a  b)";', 'auto s = R"(a b)";'),
        ("// a b\n", "// a c\n"),
        ("using A::x;\nint i;\nusing B::y;\n", "using B::y;\nint i;\nusing A::x;\n"),
        ("auto operator<=>( const T& ) const;", "auto operator<= >( const T& ) const;"),
        ("f( 100'000'000 );", "f( 100 '000' 000 );"),
        ("int x;", "intx;"),
        ("a - -b;", "a--b;"),
    ]
    failures = 0
    for old, new in same:
        if canonical(old) != canonical(new):
            print(f"should be the same: {old!r} and {new!r}")
            failures += 1
    for old, new in different:
        if canonical(old) == canonical(new):
            print(f"should differ: {old!r} and {new!r}")
            failures += 1
    print(f"{len(same) + len(different)} cases, {failures} failed", file=sys.stderr)
    return 1 if failures else 0


def main():
    if sys.argv[1:] == ["--self-test"]:
        return self_test()
    if len(sys.argv) not in (2, 3):
        print(__doc__, file=sys.stderr)
        return 2
    old_commit = sys.argv[1]
    new_commit = sys.argv[2] if len(sys.argv) == 3 else None
    names = ["git", "diff", "--name-only", "--diff-filter=M", old_commit] + ([new_commit] if new_commit else [])
    files = [path for path in subprocess.run(names, capture_output=True, check=True, text=True).stdout.split()
             if path.endswith(SOURCE_SUFFIXES)]
    differing = 0
    for path in files:
        old_text = read_version(old_commit, path).decode("utf-8", errors="surrogateescape")
        new_text = read_version(new_commit, path).decode("utf-8", errors="surrogateescape")
        if canonical(old_text) != canonical(new_text):
            print(path)
            differing += 1
    print(f"checked {len(files)} files, {differing} differ", file=sys.stderr)
    return 1 if differing else 0


if __name__ == "__main__":
    sys.exit(main())

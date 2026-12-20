# Instructions for agents

This is Kictium, Reckless Technology's build of KiCad (github.com/reckless-technology/kictium), not KiCad itself.
KiCad's own rules for agents (GitLab merge requests, its templates and trailers) do not apply here. Read `RECKLESS.md`
first: it says what Kictium changes and why, and how to build, format, test and commit. The design notes for the
features are in `docs/reckless/`.

- **Work from a GitHub issue.** A change starts on its own branch from `reckless/main` and lands as a pull request
  against `reckless/main` that says `Closes #<issue>`.
- **Commits** follow `RECKLESS.md`, "Commits": one identity, checked by the hooks in `.githooks/`.
- **Warnings are errors** with Clang and MSVC (`RECKLESS.md`, "Warnings are errors"): fix a warning at its cause.
- **Format every C, C++ or Objective-C++ file you change, whole**, with the pinned clang-format and the tree's
  `_clang-format` (`RECKLESS.md`, "Formatting"); `tools/check_format_tree.sh` is the check CI runs.
- **Test what you change**: unit tests under `qa/tests/`, and for anything visible a case in the UI suite
  (`qa/tests/ui/README.md`).
- **A file written wholly for Kictium carries the GPLv3-only notice**; a file from KiCad, or split or adapted from one,
  keeps its authors' notices unchanged (`RECKLESS.md`, the License line).
- **Do not edit generated files by hand**: `*_base.cpp` and `*_base.h` come from wxFormBuilder's `.fbp` projects, and
  an edited `.fbp` is saved again through wxFormBuilder.

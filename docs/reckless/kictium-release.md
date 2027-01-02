# Kictium: release plan and inventory

Part of issue #173. This is a plan, and steps 1 and 2 of section 7 are built (section 9). Nothing else in it has been
done: nothing is renamed outside the product-name layer, no tag is created. Line numbers are against `reckless/main` at
`61340fa14e` (2026-11-28) and will drift.

## 1. What Kictium is

Kictium is the name this fork will be released under: a variant of KiCad for engineers moving from Altium (the
Altium-style behavior, the Altium importer fixes and the house look in `RECKLESS.md` and `docs/reckless/`), distributed
under the GNU GPL version 3 only as a derived work of KiCad. The owner decided on 2026-11-28 that the fork will be
released as Kictium; the name is public. It is not being released yet, and nothing is renamed, tagged or released until
the owner says so. The repository was renamed from `reckless-technology/kicad` to `reckless-technology/kictium` on
2026-11-29; GitHub redirects the old name.

## 2. Inventory

"Becomes" is what the item turns into under Kictium branding. Kind of change: **rename** (a Kictium name), **keep**
(stays KiCad, see section 3), **decide** (decided in section 8).

### 2.1 User-facing product strings

- **Window and About titles, one per program (`m_aboutTitle`).** `kicad/kicad_manager_frame.cpp:169` (`"KiCad"`),
  `sch/sch_edit_frame.cpp:185`, `pcb/footprint_edit_frame.cpp:134`, `pcb/footprint_viewer_frame.cpp:107`,
  `sch/symbol_viewer_frame.cpp:112`; read through `GetAboutTitle()` at `include/eda_base_frame.h:578`. Becomes:
  rename: "Kictium", "Kictium Schematic Editor", and so on.
- **Manager window title.** `kicad/kicad_manager_frame.cpp:329` and `:1387` build `"KiCad " + GetMajorMinorVersion()`;
  `common/single_top.cpp:409` does the same for the relaunch name. Becomes: `"Kictium " +` the **product**
  version.
- **About box.** `common/dialog_about/AboutDialog_main.cpp:1013-1030` (`buildKicadAboutBanner`, version line from
  `GetBuildVersion()`), `dialog_about.cpp:108` (`"Version: "`), `:85-87` (icon choice); 12 lines name KiCad in that
  file. Becomes: add "Based on KiCad" line (section 6).
- **Application name and vendor.** `common/pgm_base.cpp:440` `SetVendorName( "KiCad" )`, `:441` `SetAppName( pgm_name
  )`, `kicad/kicad.cpp:104` `SetAppDisplayName( "KiCad" )`. Becomes: the vendor and display name; the program
  name follows the executable.
- **Translatable strings naming KiCad.** 275 single-line `_( "..KiCad.." )` calls in 144 files, for example
  `common/startwizard/startwizard.cpp:97` ("Welcome to KiCad %s"), `kicad/menubar.cpp:186` (`AddQuitOrClose`,
  "KiCad"); about 12,450 occurrences of "KiCad" in 4,666 `.cpp`/`.h` files in all, nearly all of them license headers
  and comments. Becomes: the 275 after review (some, such as "Import Non-KiCad Project..",
  `kicad/menubar.cpp:120`, stay); leave comments.
- **Translations.** 46 `.po` files in `translation/pofiles/`, about 700 lines each naming KiCad (705 in `de.po`).
  Becomes: a changed msgid loses its translation until retranslated; see 7.1.
- **Splash screen.** `common/pgm_base.cpp:335` builds it from `BITMAPS::splash`, but inside `#if 0` (disabled
  upstream); art in `resources/bitmaps_png/banners/splash_1240.afdesign` and the `splash*.png` entries at
  `common/bitmap_info.cpp:7724-7789`. Becomes: the art now, so it is right the day the splash returns.
- **Help and menu links.** 12 `https://go.kicad.org` and 2 `https://docs.kicad.org` URLs in `.cpp`/`.h`;
  `common/startwizard/startwizard.cpp:114` and `common/tool/common_control.cpp:299` append `GetMajorMinorVersion()` to
  the documentation URL. Becomes: keep the documentation links (KiCad's docs are correct for the base version);
  relabel menu text; remove the donate link and point "Report a Bug" at this repository's issues
  (section 8, decision 8).
- **Plugin and Content Manager.** `include/settings/kicad_settings.h:27` default repository
  `https://repository.kicad.org/repository.json`; `kicad/pcm/pcm.cpp:64` and `:708-712` gate packages on the base
  version. Becomes: keep the repository and the gating; the base version, not Kictium's, must feed them.
- **Update check.** `kicad/update_manager.cpp:77` posts to `https://downloads.kicad.org/api/v1/update` with
  `GetSemanticVersion()` at `:209`; `KICAD_UPDATE_CHECK` is ON by default (`CMakeLists.txt`). Becomes: **must not**
  run unchanged: it would offer KiCad releases to Kictium users. Off, or pointed at our own release feed (decide).
  **Done (#203):** a Kictium build reads `https://recklesstechnology.com/updates/kictium.json`, the house manifest
  (`version`, `released`, `summary`, `page`; the page must be on recklesstechnology.com), and compares its `version`
  with the Kictium version, never the base. A 404, no network or a malformed file says nothing to the user and logs
  a trace under `KICAD_UPDATE_CHECK`. The plugin and content manager keeps KiCad's repository. The logic is
  `common/kictium_update_feed.cpp`; its tests are `qa/tests/common/test_kictium_update_feed.cpp`.
- **Python and the API.** `common/api/api_handler_common.cpp:85-95` reports `full_version` and the base major, minor
  and patch; the client library is KiCad's `kipy`; `KICAD_API_SOCKET` and `KICAD_API_TOKEN` set at
  `common/api/api_plugin_manager.cpp:524-525` and `:633-634`. Becomes: keep the names and the base version; add the
  Kictium version as a new field (5.2).
- **Crash reporting.** `common/app_monitor.cpp:189` and `:197` tag reports with the version; `KICAD_USE_SENTRY` is OFF
  by default. Becomes: stays off; if ever on, tag with both versions.
- **Generated file text.** `GetBuildVersion()` is written into exports at 22 call sites, for example
  `pcb/pcbplot.cpp:296` (`%TF.GenerationSoftware,KiCad,Pcbnew,%s`),
  `pcb/exporters/export_gencad_writer.cpp:1030`, `pcb/pcb_io/odbpp/odb_entity.cpp:200`,
  `pcb/exporters/step/step_pcb_model.cpp:4236`. Becomes: decide per format: a vendor field that tools match on
  stays "KiCad"; free text can say Kictium (decide).

### 2.2 Executable and library names

- **Executables: `kicad`, `kicad-cli`, `eeschema`, `pcbnew`, `gerbview`, `pl_editor`, `pcb_calculator`.**
  `kicad/CMakeLists.txt:136,143`; `sch/CMakeLists.txt:682`; `pcb/CMakeLists.txt:741`;
  `gbr/CMakeLists.txt:102`; `dws/CMakeLists.txt:71`; `calc/CMakeLists.txt:93`; `cvpcb` is
  a library (`fp/CMakeLists.txt:61`). Becomes: the user-started ones (`kictium`, `kictium-cli` at least) so
  both can be installed; the sub-programs are decide.
- **Libraries: `kicommon`, `kigal`, `kiapi`, `kiface` plug-ins.** `common/CMakeLists.txt:598`,
  `common/gal/CMakeLists.txt:114`, `api/CMakeLists.txt:79`, `CMakeLists.txt:723-738` (`KIFACE_PREFIX`,
  `KIFACE_SUFFIX`). Becomes: keep: internal, installed under the program's own library directory.
- **Install directories.** `CMakeLists.txt:760-826`: `share/kicad`, `share/doc/kicad`, `lib/kicad`, and a macOS bundle
  tree. Becomes: rename to `kictium`, otherwise a package conflicts with an installed KiCad's files.
- **API socket.** `common/api/api_server.cpp:83-89` binds `/tmp/kicad/api.sock`. Becomes: two running programs
  would fight over one socket.
- **Credential store schema.** `libs/kiplatform/os/unix/secrets.cpp:30` uses `"org.kicad.kicad"`. Becomes: rename, so
  the two do not share stored secrets.

### 2.3 macOS bundle identifiers and Info.plist files

`KICAD_BUNDLE_ID` defaults to `org.kicad.kicad` (`CMakeLists.txt:174`), and `cmake/KiCadAppNames.cmake:12` sets
`KICAD_REVERSE_DOMAIN` to `org.kicad`. There are six templates in `resources/macos/plist/` (`kicad`, `eeschema`,
`pcbnew`, `gerbview`, `pcb_calculator`, `pleditor`), each with a `CFBundleIdentifier`; `kicad.Info.plist.in` has
`CFBundleName` `KiCad` (`:34`), `CFBundleExecutable` `kicad` (`:28`), `CFBundleShortVersionString` `@KICAD_VERSION@`
(`:36`) and `CFBundleVersion` `@KICAD_VERSION_FULL@` (`:38`), `CFBundleDocumentTypes` (`:5-25`, file types by
extension), and imported type declarations `org.kicad.step` and `org.kicad.vrml` (`:53`, `:69`).
Becomes: bundle ids under a Kictium reverse-domain (decide the domain), `CFBundleName` and the document type names
renamed, the two version keys taking the **product** version, the extensions and the imported type identifiers kept.
The Quick Look and Thumbnail extensions (`utils/quicklook`) are renamed with the bundle. Mac user data is mapped to a
directory called `kicad` at `common/paths.cpp:553-560`.

### 2.4 Linux desktop entries, MIME types and icons

- Five launchers, `resources/linux/launchers/org.kicad.{kicad,eeschema,pcbnew,gerbview,pcbcalculator}.desktop.in`:
  `Name=KiCad`, `Exec=...kicad %f`, `StartupWMClass=@KICAD_APP_NAME@`, `MimeType=application/x-kicad-project;`.
  The ids come from `cmake/KiCadAppNames.cmake:12-21` (`org.kicad.kicad`, and `org.kicad.KiCad` for Flatpak). Becomes:
  Kictium ids, names and `Exec`; the `MimeType` values stay.
- One AppStream file, `resources/linux/metainfo/org.kicad.kicad.metainfo.xml.in`: `<id>` (`:5`), `<name>` (`:7`),
  six `<binary>` entries (`:17-22`), URLs to `kicad.org` and `gitlab.com/kicad/code/kicad` (`:71-77`),
  `<developer_name>` (`:81`), screenshots hosted by KiCad (`:57-67`). Becomes: Kictium id and name, our own homepage
  and source URLs, our own screenshots, developer "Reckless Technology"; keep the `<provides>` link only if we want
  software centers to treat the two as one application, which we do not.
- Two MIME files, `resources/linux/mime/kicad-kicad.xml.in` (8 globs) and `kicad-gerbers.xml.in` (3): the type names
  `application/x-kicad-*` and the globs stay; the file name and `<comment>` strings ("KiCad Project") change. The file
  name matters: `kicad-kicad.xml` installed by both programs would collide in `/usr/share/mime/packages`, so ours is
  renamed and declares the same types.
- Icons: 107 files in `resources/linux/icons/hicolor`, named by `KICAD_ICON_PREFIX` and `KICAD_MIME_ICON_PREFIX`
  (`cmake/KiCadAppNames.cmake:15-20`); renamed with the artwork (2.7).

### 2.5 Windows installer, registry and file associations

This repository holds **no installer**: no NSIS, WiX or CPack script (`git grep` for them finds nothing outside
third-party CMake finders). Upstream builds its installer in a separate repository. What is here:

- Version resources, `resources/msw/*.rc` (8 program `.rc` files, 7 DLL `.rc` files, 9 for the test programs), through
  `resources/msw/kiwin32.rc`: `ProductName` `"KiCad EDA"` (`:85`), `LegalCopyright` `"Copyright The KiCad Developers"`
  (`:81`), `FileDescription`, `InternalName` and `OriginalFilename` per program, `FILEVER` and `PRODVER` from the
  version header. Becomes: `ProductName` Kictium; `LegalCopyright` extended, never replaced (section 3); file names
  follow 2.2.
- The AppUserModelID, `libs/kiplatform/os/windows/environment.cpp:431-434` (`Kicad`, `Kicad`, then
  `KICAD_MAJOR_MINOR_VERSION`): rename the first two parts; keep the base version in it.
- Registry: the 3D preview handler registers shell keys, `utils/preview_handlers/kicad_3d_model_preview_handler/
  kicad_3d_preview_register.cpp:36-227`, and `3d-viewer/dialogs/model_preview_manager_windows.cpp:77-83` reads
  `HKEY_CURRENT_USER` and `HKEY_CLASSES_ROOT`. Rename our handler's keys and class id so it does not replace KiCad's.
- File associations and the installer itself: to be written. They have to register the existing extensions under the
  Kictium program id, and must not claim an association from an installed KiCad without asking.

### 2.6 Settings directory and environment variables

Detail in section 4. The names:

- Paths: `KICAD_CONFIG_HOME` (`common/paths.cpp:622`), `KICAD_CACHE_HOME` (`:448`), `KICAD_DOCUMENTS_HOME` (`:39`),
  `KICAD_STOCK_DATA_HOME` (`:220`), and the build-time `KICAD_CONFIG_DIR` (`CMakeLists.txt:409-411`, default `kicad`),
  `KICAD_PATH_STR` (`include/paths.h:36-40`: `KiCad` on macOS and Windows, `kicad` elsewhere).
- Library locations: the versioned variables are built by `ENV_VAR::GetVersionedEnvVarName`,
  `common/env_vars.cpp:84`: `KICAD10_SYMBOL_DIR`, `KICAD10_FOOTPRINT_DIR`, `KICAD10_3DMODEL_DIR`,
  `KICAD10_TEMPLATE_DIR`, `KICAD10_3RD_PARTY` (the number is the base major version), plus `KICAD_USER_TEMPLATE_DIR`,
  `KICAD_PTEMPLATES`, `KICAD_LTSPICE_LIB`, `KIPRJMOD` (`common/env_vars.cpp:38-48`) and the program-root `KICAD`
  (`common/pgm_base.cpp:429`).
- Behavior switches, about 20: for example `KICAD_SOFTWARE_RENDERING`, `KICAD_RUN_FROM_BUILD_DIR`,
  `KICAD_ENABLE_WXTRACE`, `KICAD_MERGETOOL_AUTO`, `KICAD_INHIBIT_SETTINGS_WRITE`.

### 2.7 Icons and logos

- Application icons: `icon_kicad` and `icon_kicad_nightly` as `.ico`, `.png`, `.xpm` in `resources/bitmaps_png/icons/`,
  used by `resources/msw/kiwin32.rc:7-9` and `common/dialog_about/dialog_about.cpp:85-87`; `icon_kicad.icns` for macOS.
- Per-program icons (`icon_eeschema_*`, `icon_pcbnew_*`, and so on): 75 files named `icon_kicad*`, `splash*` or
  `about*` in `resources/bitmaps_png/png/`, each in light, dark and `reckless` themes and several sizes, among 10,458
  files under `resources/bitmaps_png`.
- File-type icons: `fileicon_*.ico` (`resources/msw/kiwin32.rc:11-16`) and the macOS `kicad_doc.icns`; these show a
  KiCad-branded document, so they get Kictium artwork or neutral ones (decide).
- The splash and About artwork (2.1).
- The toolbar and tool icons (the other 10,000 files) are not the product's identity and stay.

## 3. What stays KiCad

- **File formats and extensions: `.kicad_pro`, `.kicad_sch`, `.kicad_pcb`, `.kicad_sym`, `.kicad_mod`, `.kicad_wks`,
  `.kicad_dru`, library tables, and the `(kicad_pcb ..)` / `(generator "pcbnew")` headers.** Why: The issue requires
  files to move freely between the two programs. The version stamps are the base version
  (`pcb/pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.cpp:332`), which tells KiCad whether it can read the file.
- **MIME type names `application/x-kicad-*` and macOS type ids `org.kicad.step`, `org.kicad.vrml`.** Why: They name
  file formats, not the product. Renaming would stop a file manager offering either program for the other's files.
- **`KICAD10_*_DIR`, `KICAD_USER_TEMPLATE_DIR`, `KIPRJMOD`, `KICAD_API_SOCKET` and `KICAD_API_TOKEN`.** Why: Project
  files, library tables and third-party plug-ins and scripts contain `${KICAD10_SYMBOL_DIR}` and read the API
  variables. Renaming breaks every library table and plug-in that moves between the programs. Kictium sets them to its
  own directories.
- **The numbering of those variables (`KICAD10_`).** Why: It is the base major version; see section 5.
- **Public libraries' and plug-ins' names: `kipy`, the KiCad Python API, the PCM schema and `repository.kicad.org`.**
  Why: Third-party packages are built and published against KiCad's names and versions.
- **Copyright and license notices: about 5,475 `Copyright The KiCad Developers` file headers, `AUTHORS.txt`,
  `copyright.h`, `LICENSE*`.** Why: GPLv3 section 4 requires them kept intact; our additions go beside them (section
  6).
- **Code identifiers: the `KICAD_` CMake options and C++ macros, class names such as `KICAD_MANAGER_FRAME`,
  `kicommon`, namespaces.** Why: This is a product rename, not a code rename: renaming would touch thousands of files
  and make every fix taken from upstream conflict.
- **Documentation links (`docs.kicad.org`, `go.kicad.org`).** Why: They are correct for the base version.

## 4. Settings isolation

Today KiCad 10.99 and this fork share their directories: configuration `<config>/kicad/10.99`
(`common/paths.cpp:635-639`: `KIPLATFORM::ENV::GetUserConfigPath()`, then `KICAD_CONFIG_DIR`, then
`GetMajorMinorVersion()`), cache `<cache>/<KICAD_PATH_STR>/10.99` (`:454-455`), documents
`<documents>/<KICAD_PATH_STR>/10.99`
(`:44-45`, holding user libraries, templates and Plugin and Content Manager packages), plus `/tmp/kicad/api.sock`
and the credential schema. A stock KiCad 10.99 nightly and this fork would overwrite each other's files, and so would
the released Kictium and an installed KiCad 11 that happens to share a base version.

Plan: three changes.

1. `KICAD_CONFIG_DIR` already exists at `CMakeLists.txt:409`, so the configuration directory needs only the default
   `kictium`. Cache and documents use `KICAD_PATH_STR` (`include/paths.h:36-40`): give it a Kictium value
   (`Kictium` / `kictium`). The macOS directory at `common/paths.cpp:558` and the Flatpak guesses at
   `common/settings/settings_manager.cpp:755-770` are literal `kicad` strings; change them.
2. Keep the **version subdirectory** as the base version (`10.99`). Settings files are versioned by KiCad's own schema,
   and the base version is what the migration code compares; a Kictium-only number there would break the migration
   comparison (`settings_manager.cpp:773-776`).
3. Rename the API socket (`common/api/api_server.cpp:83-89`) and the credential schema
   (`libs/kiplatform/os/unix/secrets.cpp:30`).

`KICAD_CONFIG_HOME`, `KICAD_CACHE_HOME` and `KICAD_DOCUMENTS_HOME` keep working: they override the location, they do
not name it.

**Importing KiCad's settings on first run.** KiCad already has the mechanism: the start wizard offers "Import settings
from a previous version" (`common/startwizard/startwizard_provider_settings.cpp:55-97`) and calls
`SETTINGS_MANAGER::MigrateFromPreviousVersion` (`:217`); the candidate list comes from
`SETTINGS_MANAGER::GetPreviousVersionPaths` (`common/settings/settings_manager.cpp:736`), which scans the program's
own configuration base directory for versions up to and including its own (`:773-776`). Recommendation: **offer it,
never do it silently**, which is also what Altium users arriving from KiCad would expect. Add the KiCad configuration
base directories to the list `GetPreviousVersionPaths` builds (`:741-770`, which already adds extra bases for
Flatpak), label them "KiCad", and let the user choose. The offer is one-way and a copy; Kictium never writes to
KiCad's directory. Because the migration copies the files of one version, it must refuse a KiCad directory whose
version is newer than the base (the existing comparison does that). It is offered (section 8, decision 4).

## 5. Versioning

### 5.1 Scheme

The house scheme (the `reckless-releases` skill, `references/pipelines.md`): `MAJOR.MINOR` from the nearest annotated
two-component tag `vMAJOR.MINOR`, `BUILD` the number of commits since it, so `v1.0` with 57 commits after it is
`1.0.57`; the workflow creates the three-component tag `v1.0.57` for a release, and a tag on the commit itself gives
`.0`. The query is `git describe --tags --long --match 'v[0-9]*.[0-9]*' --exclude 'v*.*.*'`. Upstream's tags in this
repository are three components with no `v` (`10.99.0`), so the two never collide; the match pattern is what keeps
them apart, and it must be applied in both directions (5.3).

### 5.2 Two versions, kept apart

- ****KiCad base version**:** `10.99.0` / `KICAD_SEMANTIC_VERSION`, `cmake/KiCadVersion.cmake:36` (never from a git
  tag) / everything below in "takes the base"
- ****Kictium product version**:** `1.0.57` / new, from the tag and the commit count / everything below in "takes the
  product"

**Takes the base version** (unchanged, through `GetMajorMinorVersion()`, `GetMajorMinorPatchVersion()`,
`GetMajorMinorPatchTuple()`, `GetSemanticVersion()` in `common/build_version.cpp`):

- the settings, cache and documents version directory (`common/paths.cpp:45,455,635`; `settings_manager.cpp:936`);
- the versioned library variables, `KICAD%d_` (`common/env_vars.cpp:84`);
- Plugin and Content Manager compatibility (`kicad/pcm/pcm.cpp:64,169,708-712`);
- the API version reply (`common/api/api_handler_common.cpp:92-95`) and the `kiapi` `SOVERSION`
  (`api/CMakeLists.txt:130`);
- the file-format version stamps and generator version in every file written (24 files call `GetMajorMinorVersion()`,
  for example `pcb/pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.cpp:333`, `sch/sch_io/kicad_sexpr/writers/
  sch_writer_v10.cpp:800`, `common/drawing_sheet/ds_data_model_io.cpp:167`);
- DRC and ERC report headers (`pcb/drc/drc_report.cpp:158`, `sch/erc/erc_report.cpp:170`);
- the documentation URL (`startwizard.cpp:114`, `common_control.cpp:299`);
- the remote-symbol protocol versions (`sch/widgets/panel_remote_symbol.cpp:510,794,803`);
- the Windows AppUserModelID (`libs/kiplatform/os/windows/environment.cpp:434`);
- `KICAD_IS_NIGHTLY` (derived from minor `99`, `cmake/BuildSteps/WriteVersionHeader.cmake:41`).

**Takes the product version:**

- `--version` and `kicad-cli version`, the About box version line (`AboutDialog_main.cpp:1024`, which today shows
  `GetBuildVersion()`);
- the window titles that print a version (`kicad_manager_frame.cpp:329,1387`, `single_top.cpp:409`);
- the Windows `FILEVER` and `PRODVER` resources (`WriteVersionHeader.cmake:46-49`), the macOS
  `CFBundleShortVersionString` and
  `CFBundleVersion`, the AppStream `<release>`;
- the update check (`update_manager.cpp:209`), if it is kept, and any crash report tag.

`GetBuildVersion()` is called from 22 export writers; each is reviewed (2.1). The default for a writer is that the
"software" text carries both: `Kictium 1.0.57 (KiCad 10.99.0)`.

### 5.3 Where it plugs into CMake

1. `cmake/KiCadVersion.cmake:36` stays as it is: the version of KiCad that Kictium started from.
2. New `cmake/KictiumVersion.cmake`, included from `cmake/BuildSteps/WriteVersionHeader.cmake` after
   `KiCadFullVersion.cmake`. It runs the `git describe` above through the same
   `execute_process` pattern as `cmake/CreateGitVersionHeader.cmake:20-60` and sets `KICTIUM_VERSION_MAJOR`,
   `_MINOR`, `_BUILD`, `KICTIUM_VERSION` (`1.0.57`) and `KICTIUM_VERSION_FULL`. With no tag reachable (a shallow
   clone, a source archive) it falls back to `0.0.0-unknown`, as KiCad's file does with `10.99.0-unknown`, and
   says so when it configures.
3. `CreateGitVersionHeader.cmake:28` runs a plain `git describe --dirty`, which after the first Kictium tag would
   return `v1.0-57-g...` and replace the base version string. Add `--match '[0-9]*.[0-9]*.[0-9]*' --exclude 'v*'`
   to it (under the same option), so the base string stays upstream's.
4. `WriteVersionHeader.cmake:68-86` emits the new macros beside the existing ones; `include/build_version.h` and
   `common/build_version.cpp` gain `GetProductVersion()` and `GetProductName()`. Nothing existing changes meaning.
5. `KICAD_VERSION_EXTRA` (`common/CMakeLists.txt:35`) keeps its role. Today `reckless` there selects the house defaults
   (`CMakeLists.txt:183`) and is appended to the full version, giving `10.99.0-7145-g61340fa14e-reckless`. Under
   Kictium the full string reads `Kictium 1.0.57 (based on KiCad 10.99.0-7145-g61340fa14e)`, and the `-reckless`
   suffix is
   no longer needed for identity.
6. The Windows resource macros are 16-bit per field (65,535). `BUILD` is far below that.

### 5.4 Tags

- A mark is an annotated tag `vMAJOR.MINOR` (`v1.0`) on `reckless/main`; the release workflow adds `vX.Y.Z`.
  No prefix is used, since upstream's tags have none (section 8, decision 3).
- **A rebase breaks a tag.** A mark on a commit that is later rebased is no longer an ancestor of the new head, so
  `git describe` stops finding it and the build number resets. `reckless/main` is therefore never rebased onto
  upstream (section 8, decision 1); the `pre-rebase/2026-11-23` tag is from an earlier rebase.
- `v1.0` on the head gives `1.0.0`; the count of commits since a mark is only meaningful on a linear history, which
  the repository's rebase-only rule provides.

## 6. GPL compliance (GPLv3 sections 4 to 6)

**Section 4, verbatim copies:** keep every file's license and copyright header (about 5,475 files carry
`Copyright The KiCad Developers`), `LICENSE`, `LICENSE.GPLv3` and the other `LICENSE*` files, `LICENSE.README`
and `AUTHORS.txt`. The renaming work never edits them. A script that touches strings must exclude headers.

**Section 5, modified versions:** "prominent notices stating that you modified it, and giving a relevant date."

- `RECKLESS.md` already says the fork is modified, not endorsed by the KiCad project, and gives a date (2026-11-22).
  It becomes `NOTICE` at the top level (or is kept and linked from one), stating: Kictium is based on KiCad, the
  licenses are unchanged, the modifications are the commits `git log upstream/master..reckless/main`, and the date.
- The About box carries "Based on KiCad" with the KiCad version and a link to KiCad's source, beside the existing
  copyright credit. `kicad-cli --version` prints the same line.
- Each modified file keeps its header; a file written wholly for Kictium carries the Kictium GPLv3-only header
  (SPDX `GPL-3.0-only`, "Copyright Reckless Technology"), and a file split or adapted from a KiCad file keeps
  KiCad's, and we do not add a header to files we did not otherwise change. The git history is the per-file record of
  changes; `NOTICE` points to it.
- A notice that the fork is not endorsed by the KiCad project stays.
- The whole work is licensed under GPLv3 only as a whole (section 5(c)), the owner's decision of 2026-12-05; files from
  KiCad keep their "or later" notices, which permit version 3, and files written wholly for Kictium carry a
  GPLv3-only notice. `LICENSE.README` says so.

**Section 6, conveying object code:** every binary is accompanied by the corresponding source, by one of:

- a written offer valid for at least three years, in the package, or
- the source itself in the package, or
- (for a download) the same place offering the source (6(d)): the repository tag for that exact release.

Per platform: the Windows installer and the macOS disk image each carry the text of the offer on its license screen
and in the install directory (`NOTICE`, `LICENSE*`), with the release tag's URL on `github.com/reckless-technology`;
the Linux package carries it in `/usr/share/doc/kictium/` and links the tag; every release page links the tag and
attaches a source archive of that tag. The build scripts and the third-party versions needed to rebuild
(`vcpkg.json`, `vcpkg-configuration.json`, `install-deps.sh`) are part of the corresponding source and stay in the
tag. The source must remain available for three years after the last release; a repository rename keeps old URLs
working by redirect, but the offer states the new URL and the tag, not a branch.

**Third-party licenses in the tree** (`LICENSE.README`, taken from each library's own license file or file headers;
the license files are those under `thirdparty/`, the `LICENSE*` files at the top level and those of the demos):
Apache-2.0 (a part of `libs/kimath/include/math/util.h`, Khronos's EGL header in glad), (WTFPL OR CC0-1.0) AND
Apache-2.0 (the glad loader), BSL-1.0 (clipper2, libcontext, pegtl, turtle), ISC (earcut in
`polygon_triangulation.h`, markdown2html's Sundown parser and Houdini renderer), MIT (argparse, fmt, nlohmann_json,
picosha2, the Vulkan Memory Allocator, the AltiumSharp-derived parts of the Altium writers, sentry-native when it is
built, and more), BSD-2 (gzip-hpp, libpopcnt, nanoflann), BSD-3 (rapidcsv, the `kibis` files), GPLv2 or later
(dxflib), GPLv2 (potrace; libemf2svg and its libuemf, whose source files state no version), LGPLv2 or later (libwmf,
planegcs), MPL-2.0 (eigen), zlib (nanosvg), CC0 (expected), public domain (lemon), GPLv3 or later (3dxware_sdk,
rtree, zint, the rest), the SIL Open Font License 1.1 (the house fonts, the Xenon bitmap font, most of the fonts libwmf
installs) and the Ubuntu Font Licence (the default bitmap font). The demos are each under their own license (CC BY-SA
4.0 for most; CERN-OHL-S, CERN-OHL-P, Apache-2.0, and CC BY-NC-SA 4.0 with an exemption for stickhub), as are the
test files in `qa/data`, which are not installed. The code's licenses are compatible with a GPLv3 whole except where
that is not settled: libemf2svg is under the GPL version 2 with no version stated, and whether that is "version 2
only" or "or later" is the owner's question (#568). **Binary packages bundle more than the tree**: wxWidgets (wxWindows
License), OpenCascade (LGPL-2.1 with exception), Boost, Python, Protobuf, and the system libraries a Windows or macOS
package carries. Each package's `THIRD-PARTY-LICENSES.txt` lists those with their licenses, generated from what the
build found, not from this file; `NOTICE` says only that the program is a modified KiCad and where its source is.
KiCad's libraries (symbols, footprints, 3D models) are distributed separately under CC-BY-SA 4.0 with an exception;
if Kictium bundles them, their license text is in the package and they are named as KiCad's.

## 7. Order of work

Steps 1 to 5 were built behind a CMake branding option, so that a normal build and every upstream rebase were
unchanged while the work was built. It was on by default from 2026-11-29 (section 8, decision 11) and **removed once the
rebranding had landed (issue #209): Kictium is always branded, and there is one build.**

- **Step 0.** This plan, merged.
- **Step 1.** The branding option; `KictiumVersion.cmake` and the new version macros and functions (5.3). Tests:
  the two versions come out apart; the base-version uses (5.2) are unchanged.
- **Step 2.** A product-name layer: `GetProductName()` and a token for the 275 strings (7.1); window titles and About
  box; "Based on KiCad" and `NOTICE`; `--version`.
- **Step 3** (built, 9.5). Settings isolation (section 4): `KICAD_CONFIG_DIR`, `KICAD_PATH_STR`, the macOS directory,
  the socket, the credential schema, the optional import of KiCad's settings. Tested by launching with a scratch home
  and checking nothing outside it is read or written.
- **Step 4.** Package identity: program and package names, desktop entries, AppStream, MIME file name, `Info.plist`
  identifiers, `.rc` strings, the registry keys and class id, install directories. Co-install test: KiCad and Kictium
  packages installed together.
- **Step 5.** Artwork: icons, About art, splash; replaced under new names. The update check retargeted or disabled.
- **Step 6.** An install test per platform from the CI packages: starts, About shows both versions, opens a KiCad
  file, saves it, KiCad opens it, no file outside the Kictium directories changed.
- **Step 7.** Release, on the owner's word only: (the build has been Kictium since 2026-11-29; section 8,
  decision 11) cut the release
  branch, tag `v1.0`, build, sign, publish with the source offer, **then rename the repository** `kicad` to `kictium`
  (GitHub keeps redirects; update the remote URLs, the clone paths in our docs and `NOTICE`'s source URL). Without the
  option: release.

Nothing is created or renamed in GitHub before step 7. The rename comes last because the redirect makes the old URL
work, but a source offer, a package and a release page should all carry the final one.

### 7.1 Translations

The 275 strings are translated in 46 languages. A changed msgid orphans its translation. Options: (a) change the
msgid and accept untranslated English text for those strings until retranslated; (b) replace the literal with a
`%s` and the product name, a one-time edit of the msgid and every `.po` entry by script, which also makes the next
rename trivial; (c) leave the msgid and substitute at display time, which would also rewrite "Non-KiCad". Recommended:
(b), applied by a script that rewrites source and `.po` together, and a test that fails if a user-facing string
contains a literal product name.

## 8. Decisions (owner, 2026-11-28)

1. **No rebasing.** `reckless/main` is never rebased onto upstream, so a release tag and the commit count that follows
   it stay valid. Selected upstream fixes are taken one at a time (`RECKLESS.md`, "Keeping up with upstream"). As
   decided on 2026-11-28 this began at `v1.0`; the owner made it hold from 2026-11-29.
2. **Every executable is renamed** with a `kictium` prefix: `kictium` (the project manager), `kictium-cli`, and the
   editors, which take a short name (issue #450, owner, 2026-12-05): `kictium-sch` (schematic editor),
   `kictium-pcb` (PCB editor), `kictium-gbr` (Gerber viewer), `kictium-dws` (drawing sheet editor), `kictium-calc`
   (PCB calculator), `kictium-fp` (footprint assignment) and `kictium-img` (image converter). Everything that follows
   the program's name has the short name too: the kiface modules (`_kictium-pcb.kiface`), the macOS bundles, the icons
   and launchers (`com.recklesstechnology.kictium.pcb.desktop`), the CMake targets (`pcb`, `pcb_kiface`, `qa_pcb`) and
   the settings files in the configuration directory (`pcb.json`, `sch.json`, `gbr.json`, `dws.json`, `calc.json`,
   `fp.json`, `img.json`, and `sch_symbol.json` and `pcb_footprint.json` for the symbol and footprint editors). A
   settings file that exists under its earlier name (`pcbnew.json`) is copied to the new name the first time the
   program runs and the new file is missing; the old file is left in place. Nothing collides with an installed
   KiCad's programs.
3. **Tags are `v1.0`**, as in the other Reckless products. Upstream's tags are bare numbers (`10.0.8`, `10.99.0`),
   and the base version's `git describe` is filtered to them (section 5).
4. **The one-way import of KiCad's settings is offered on first run**, through the start wizard's existing migration
   (section 4). Nothing is ever written to KiCad's directory.
5. **The application identifier is `com.recklesstechnology.kictium`** (macOS bundle identifier, Linux desktop entry
   and AppStream identifier).
6. **The GPL is what is required, and it is respected.** Kictium is a derived work of KiCad, published under the same
   license with its source public; no other permission is sought. The repository stays public, the downloads are on
   the Reckless website, and the update check reads the Reckless releases feed, as the other Reckless programs do.
7. **Exported files name Kictium as their generator**, in the form "Kictium <version> (based on KiCad <base version>)",
   so a downstream tool that looks for "KiCad" still finds it and a bug report from a file can name the Kictium version
   (owner, 2026-11-29).
8. **The Help menu's donate link is removed**, and "Report a Bug" goes to this repository's issues.
9. **The packages bundle KiCad's stock symbol, footprint and 3D-model libraries**, with the credit their CC-BY-SA 4.0
   license asks for. **Kictium has its own file-type icons**, original artwork in a style much closer to Altium's
   document icons than to KiCad's (a document page with a short type badge), not copies of anyone's artwork.
10. **The first release is `v1.0`**, cut when the product changes are finished.
11. **The fork builds as Kictium** (owner, 2026-11-29). It was the default of a branding option, and the option was
    removed with the rebranding (issue #209): there is one build, and it is Kictium. This brings forward only the first
    half of step 7;
    tagging, the release and the repository rename still wait for the owner's word.

## 9. As built (steps 1 to 3)

Issue #192. This was built behind a branding option, which was off by default when it was built, on by default
from 2026-11-29 (issue #201) and removed in issue #209: Kictium is always branded. The text below describes what the
build does; where it says what a "stock" build did, that is KiCad's behavior for comparison.

### 9.1 The option and the two versions (step 1)

- **There is no branding option.** The build is Kictium whatever `KICAD_VERSION_EXTRA` says.
- **`cmake/KictiumVersion.cmake`** runs `git describe --tags --long --match 'v[0-9]*.[0-9]*' --exclude 'v*.*.*'` and
  sets `KICTIUM_VERSION_MAJOR`, `_MINOR`, `_BUILD` (commits since the mark) and `KICTIUM_VERSION`. The `--exclude` is
  from section 5.1: without it the release tag `v1.0.57` would be found as the mark. With no mark reachable the version
  is `0.0.<all commits>-untagged`, and with no git history at all `0.0.0-unknown`; both are said when it runs, at
  configure time and at every build.
- **`WriteVersionHeader.cmake`** includes it and writes `KICTIUM_VERSION`,
  `KICTIUM_VERSION_FULL` (`Kictium 1.0.57 (based on KiCad 10.99.0-7145-g61340fa14e)`) and the parts into
  `kicad_build_version.h`.
- **The base version is separate.** `CreateGitVersionHeader.cmake` now runs `git describe --dirty --match '[0-9]*'
  --exclude 'v*'`, so only upstream's numeric tags make it; a `v1.0` mark cannot replace it. Checked: the base
  `KICAD_VERSION` is the same string before and after the mark (`10.99.0-7160-g22ff1eb900`).
- **C++** (`include/build_version.h`): `GetProductName()`, `GetKictiumVersion()`, `GetKictiumMajorMinorVersion()`,
  `GetKictiumVersionFull()`, `GetProductMajorMinorVersion()` (Kictium's `1.0`), `GetProductBuildVersion()`,
  `GetBasedOnKiCadNotice()` and `GetSourceCodeUrl()`. Every use in 5.2 under "takes the base version" still calls the
  old functions, untouched.
- **Tests.** `tools/reckless/test_kictium_version.py` (ctest `reckless_kictium_version`) builds a scratch repository
  with an upstream-style tag, runs the real header step, and checks: untagged gives `0.0.N-untagged`; after `v1.0` and
  two commits `1.0.2`, with the base version unmoved; a three-component `v1.0.9` is not a mark; `v1.1` replaces `v1.0`;
  no history gives `0.0.0-unknown`. `qa_common`'s `ProductName` suite covers the C++ side.

### 9.2 The product-name layer (step 2)

The plan's option (b), with a token that is looked up before it is replaced:

- A user-facing string that names the program is written `_PRODUCT( "Welcome to {product} %s" )`. `_PRODUCT()`
  (`include/i18n_utility.h`) is `SubstituteProductName( _( x ) )`: the lookup has the token in the message id, so a
  translation keeps it, and then `{product}` becomes `GetProductName()`, `KiCad` or `Kictium`. Where a string is stored
  and translated later (`_HKI`, as in a frame's `m_aboutTitle`, and the markdown help for the Bill of Materials dialog)
  the place that reads it calls `SubstituteProductName()`: `EDA_BASE_FRAME::GetAboutTitle()`,
  `GetUntranslatedAboutTitle()` and `DIALOG_BOM::OnHelp()`. A `{product}` in a plain `_()` would show as it is, and
  the check fails on it.
- **`tools/reckless/product_names.py`** finds the literals passed to `_()`, `_HKI()`, `wxPLURAL()` and `_PRODUCT()` in
  the tracked C++ (not `thirdparty/`, `qa/`, `docs/` or the translations), splits them into mentions of the program and
  mentions of KiCad itself by the rules at the top of the file (`KEEP_AFTER`, `KEEP_BEFORE`, `KEEP_STRINGS`, which are
  section 3), and with `--apply` rewrites the sources, the markdown a generated header comes from, and every `.po` entry
  (msgid and msgstr) to match. `--list` shows each mention and its class, `--check` fails on a mention that is the
  program or a stray token. It is idempotent.
- **After a wxFormBuilder regeneration** the `_base.cpp` file has KiCad in it again, because the `.fbp` was not
  rewritten. `reckless_product_names` fails, and `product_names.py --apply` puts it right.
- **New strings** are written with `{product}` in `_PRODUCT()` from the start. `translation/update-po-files.sh` extracts
  `_PRODUCT` as a keyword.
- **Run once:** 160 literals in 90 C++ files and the Bill of Materials markdown; 145 entries in each of the 45
  catalogs. 53 translations in 12 languages keep the name KiCad in their text, because the translator's number of
  mentions does not match the English one (a sentence with one mention of the program and one of a KiCad layer).
- **Where the name shows**: window and About titles (`m_aboutTitle`, the manager's `"KiCad " + version`, the
  relaunch name, `SetAppDisplayName`, "Quit KiCad"); the first-run wizard ("Welcome to Kictium 1.0"); the About box
  (the version line is the full Kictium string, and it adds "Based on KiCad <base version>", that it is
  modified and not endorsed, and the source link; the GPL text is kept); the version text of bug reports and
  `kicad-cli version --format about`; `kicad-cli --version` and `kicad-cli version`, which print the Kictium version and
  then the line "Based on KiCad <base version>".
  `kicad-cli version --format base` prints KiCad's version, for a script that names things after it; the
  CLI tests read the major version from it, since `KICAD<major>_SYMBOL_DIR` is named after KiCad's and a Kictium plain
  version is `1.0.57`.
- **`NOTICE`** at the top level says the program is a modified version of KiCad, the date of the first modification,
  the license, where the source is, and what "KiCad" names. 

### 9.2a Donate and bug links (decision 8)

Issue #194. The Help menu has no donate item (`EDA_BASE_FRAME::AddStandardHelpMenu()`) and the About box's Donate button
is hidden (`DIALOG_ABOUT`; hidden, not destroyed, because the generated base class disconnects it in its destructor).
Report Bug (the About box button and Help > Report Bug, one action), and the About box's "Bug tracker" link, go through
`GetBugTrackerUrl()` and `GetBugReportUrl()` in `build_version.cpp`, the one place the address is written:
`https://github.com/reckless-technology/kictium/issues`, and the prefilled report is
`.../issues/new?body=<escaped text>`. The text is `GetVersionInfoData()`, whose Version line is the full Kictium string
and so carries the KiCad base version too. "KiCad on the web" stays as credit, and the About box's description thanks
KiCad in a paragraph after the "Based on KiCad" notice ("Kictium is derived from KiCad. Many thanks to the KiCad
developers and community, whose work makes Kictium possible."): a courtesy, not a license requirement. That text is
built inside `buildKicadAboutBanner()`, which needs a frame, so no unit test reaches it. Step 7's rename changes that
line and `GetSourceCodeUrl()`. The `ACTIONS::donate` action itself stays defined (nothing triggers it).

### 9.3 What is not done

Steps 3 to 7 are mostly untouched: the settings directory, `KICAD_PATH_STR`, the macOS and Windows identities (the
Windows application model id in `libs/kiplatform/os/windows/environment.cpp` still says "Kicad"), the executables and
packages, the desktop entries and the `NOTICE` in the packages, the icons and About art, and the update check (which
still posts KiCad's version to KiCad's feed). Done since: `SetVendorName`, the exported files' generator text, the HTTP
user agent and the Help menu's links (section 9.5). The user-facing strings that are not translatable
(`wxT( "..." )` only) were left alone except the ones in the titles above.

### 9.5 Generator text, vendor name, user agent and Help links

`GetGeneratorVersion()` and `GetGeneratorText()` (`include/build_version.h`) are what an exported file says about the
program that wrote it: "KiCad <build version>" in a KiCad build, and "Kictium 1.0.57 (based on KiCad <base>)" in a
Kictium one (decision 7). `GetBuildVersion()` is
the KiCad base build and is called only by the definition, the KiCad API's version, the crash report's KiCad tag and the
About box; `tools/reckless/product_names.py --check` fails on any other caller, and on the literals it replaced.

| File | What it carries now | KiCad token |
|---|---|---|
| Gerber X2 (`TF.GenerationSoftware`), copper and drill | vendor `Kictium`, `Pcbnew`, the generator version | in the version |
| Gerber comment (`G04 Created by`), job file (`GenerationSoftware`) | the product name; the generator version | in the version |
| Excellon header comment | the generator text | in the text |
| Footprint position and report files | `Printed by Kictium version <generator version>` | in the version |
| IDF, GenCAD (`USER`), ODB++ (`HDR`, `SAVE_APP`, `ODB_SOURCE`) | the generator text, or `Kictium EDA` | in the version |
| IPC-2581 (`software`, `SoftwarePackage`, `AvlHeader`) | `Kictium EDA`; revision is the Kictium version | no |
| STEP, IGES, XAO, glTF metadata | `Kictium electronic assembly`; originating system `Kictium (based on KiCad) to STEP converter`; glTF generator is the generator text | in the originating system and the glTF text |
| PDF `/Producer`, step-export PDF creator | `Kictium PDF`; the generator text | in the creator |
| Specctra DSN (`host_cad`, `host_version`) | `host_cad` stays `KiCad's Pcbnew`, because routers key on it; `host_version` is the generator version | yes, kept |
| XML netlist (`<tool>`), CADSTAR netlist (`APP`), PCB Calculator data file (`tool`) | `Eeschema` or the program name, then the generator text or version | in the text |
| Board statistics JSON (`generator`) | the generator text | in the text |

Kept as KiCad, and why: the KiCad API's version reply (clients check it); the remote symbol protocol's `client_name`;
the SPICE netlist's `.title KiCad schematic` (golden netlists compare it, and a SPICE reader takes it as a comment);
PostScript and PDF font resource names (`KicadFont`); Vulkan's application name (drivers key their profiles on it); and
the module names the plotters take (`PCBNEW`, `Eeschema-PDF`), which name the editor and not the product. The vendor
name wx uses is `GetProductName()`: no settings path is built from it. The user agent is `Kictium/<version> (<platform>)
Kictium/<build date> KiCad/<base>`. The Help menu's documentation, Getting Started and online-help prompts name KiCad's
documentation, which is where they go; Get Involved goes to this repository in a Kictium build.

### 9.4 Kept as KiCad, and the cases that are judgment

Kept: file formats and file types ("KiCad symbol library files", "KiCad project file"), the KiCad API, names stored in
files and settings ("KiCad Font", "KiCad Default", "KiCad Classic", the bare "KiCad" that names a library type and the
KiCad-style one), "Non-KiCad", versions of the format ("an older version of KiCad", "Export for Older KiCad
Version", "KiCad 10.0"), KiCad layer names, and KiCad's web sites, forum, docs and donation link. Rewritten: the program
in the importers' messages ("no KiCad equivalent", "KiCad only supports"), the update notices, and the About box's
description of the suite. The unsure ones are listed in the pull request for #192.

### 9.5 As built (step 3: settings isolation and the KiCad settings import)

Issue #200. The paths and names below are Kictium's; the KiCad column is what an installed KiCad uses, for comparison.
`qa_common`'s `KictiumPaths` suite asserts Kictium's.

**Names that differ, KiCad against Kictium** (Linux; macOS and Windows by the same code, not yet run there):

| What | KiCad | Kictium |
|---|---|---|
| Configuration directory (`KICAD_CONFIG_DIR`, the CMake define) | `<config>/kicad/<base version>`; macOS `~/Library/Preferences/kicad/`, Windows `%APPDATA%\kicad\` | `<config>/kictium/<base version>`, same bases |
| Cache and documents (`KICAD_PATH_STR`) | `<cache>/kicad`, `<docs>/kicad` (`KiCad` on macOS and Windows) | `kictium` (`Kictium` on macOS and Windows) |
| macOS `Application Support` directory | `Application Support/kicad` | `Application Support/kictium` |
| API socket and its lock file | `<tmp>/kicad/api.sock`, `api.lock` | `<tmp>/kictium/api.sock`, `api.lock` |
| Credential store | libsecret schema `org.kicad.kicad` | `com.recklesstechnology.kictium`; macOS keychain service and Windows credential target get the prefix `Kictium:` |
| Windows temporary library table folder (`project.cpp`) | `%TEMP%\kicad` | `%TEMP%\kictium` |
| Flatpak guesses for our own settings (`settings_manager.cpp`) | `~/.config/kicad`, `~/.var/app/org.kicad.KiCad/config/kicad` | `~/.config/kictium`, `~/.var/app/com.recklesstechnology.kictium/config/kictium` |
| Environment | reads `KICAD_CONFIG_HOME`, `KICAD_CACHE_HOME`, `KICAD_DOCUMENTS_HOME`, `KICAD_STOCK_DATA_HOME` | reads `KICTIUM_` + the same suffix first, then the `KICAD_` one |

The configuration version subdirectory stays the base version (`10.99`), as section 4 says, so the migration's version
comparison is unchanged.

**How.** `CMakeLists.txt` sets the `KICAD_CONFIG_DIR` define to `kictium` when the cache value is
still the default `kicad` (the cache entry is not rewritten).
`include/paths.h` gives `KICAD_PATH_STR` its Kictium value. `PATHS::GetConfigDirectoryName()` is the one reader of the
define, used by the settings path, the API socket and the Windows temporary folder. `PATHS::GetLocationOverride()`
is the one reader of the four location variables.

**The import.** Nothing new in the dialog: the first-run wizard's "Configuration" page
(`STARTWIZARD_PROVIDER_SETTINGS`) is shown when `kicad_common.json` is missing from our settings directory, and its
"Import settings from a previous version" choice lists `SETTINGS_MANAGER::GetPreviousVersionPaths()`. That list
also scans KiCad's configuration directories (`GetKiCadImportBasePaths()`: `<config>/kicad`, and the
`~/.config/kicad` and Flatpak guesses), where the current base version is a candidate, which in our own directory it
never is (it is ourselves). Versions newer than the base are refused by the existing comparison. The page's label says
that KiCad's settings are among the choices and that a copy is imported. The scan is
`GetPreviousVersionPaths( ownBases, importBases, version, out )`, a static function with the places as arguments, which
is what the unit tests call. The copy is `MigrateFromPreviousVersion( source, destination )`; it opens the source for
reading only.

**Shown once.** The wizard's test is the existence of our `kicad_common.json`. Choosing "Use defaults" writes it,
"Import" copies KiCad's in, and canceling the wizard writes the defaults too (`ApplyDefaults`), so it is not shown
again after a decline, and not when Kictium settings already exist, which is what happens to a user who has run the
build before #201 made Kictium the default. A wizard killed before it finished shows again, as it did.

**Judgment calls.**

- *`KICTIUM_*_HOME` first, `KICAD_*_HOME` still read.* Section 4 only says the variables "keep working". A user who
  exports `KICAD_CONFIG_HOME` for KiCad would otherwise have Kictium share that directory, which is the collision this
  step removes; the KICTIUM name lets one program be moved alone, and the KICAD one is still honored when it is the only
  one, for scripts and portable setups. `KICAD_STOCK_DATA_HOME` is treated alike.
- *Library and program variables are untouched:* `KICAD10_SYMBOL_DIR` and the rest of the versioned set,
  `KICAD_USER_TEMPLATE_DIR`, `KICAD`, `KIPRJMOD`, `KICAD_API_SOCKET` (plug-ins and the Python API read it by that name)
  and the behavior switches (`KICAD_SOFTWARE_RENDERING`, ...) keep their names; KiCad's libraries and files stay
  compatible.
- *Project lock files stay KiCad's* (`LOCKFILE`, the `.~lock.<name>.lck` beside a project's files): they exist so two
  programs do not edit one project at once, which should include a KiCad and a Kictium.
- *No single-instance checker exists in this tree* (`wxSingleInstanceChecker` is not used); the only per-user lock and
  socket are the API server's, in one directory, so one rename covers both.
- *Credentials are not shared.* A Git password stored by KiCad is not found by Kictium and is asked for again.
- *The import drops one thing.* Environment variables in the imported `kicad_common.json` whose value is inside KiCad's
  own documents directory (`KICAD10_3RD_PARTY` set by the package manager, for example) are removed from the copy
  (`SETTINGS_MANAGER::RemoveVariablesWithin`), because left in they would send Kictium's package installs into KiCad's
  directory. Variables naming other places are kept. Library tables and everything else are copied as they are, so a
  table entry that names KiCad's documents directory by absolute path is read, not written.
- *Temporary files* (`kicad_scratch_*`, `kicad-step-*` and the like in the temporary directory) keep their names: they
  are one per run and removed, and renaming ninety of them is not isolation.
- *Not done here:* the stock data and library search paths (`/usr/share/kicad`, the `kicad` directories in
  `systemdirsappend.cpp`), which are installed content and belong to step 4's packaging; the program names in
  `kiway.cpp`, `3d_plugin_manager.cpp` and `command_mergetool.cpp` (step 4); the Flatpak and desktop identifiers beyond
  the settings guesses.

**Tests.** `qa/tests/common/test_kictium_paths.cpp` (`KictiumPaths` suite): the configuration, cache, documents and
socket paths and the override order in both builds, the import list over a scratch tree (older and equal versions
listed, newer refused, our own version skipped, the same directory once), the copy from a scratch KiCad settings
directory with checksums of that directory before and after, and the variable removal.
`qa/tests/ui/case_kictium_isolation.py` (`ctest -L ui`, `ui_kictium_isolation`): `kicad-cli version`, and pcbnew started
and quit, under strace in a scratch home and XDG directories with no `KICAD_*_HOME`, then the file listing; every path
touched under the scratch tree is checked against the program's own directories.

### 9.6 As built (GPL notices, #228)

Three files are in every package, from one place each. **`SOURCE-OFFER.txt`** says where the Corresponding Source is:
access from a designated place, under GPLv3 section 6(d) (a written offer is section 6(b), and this is not one). It is
made from `resources/reckless/SOURCE-OFFER.txt.in` by `cmake/KictiumSourceReference.cmake`: a build exactly on a
release tag (`vX.Y.Z`) names that tag, any other build names its full commit, with the source archive and tree on
`github.com/reckless-technology/kictium`; no URL carries the build's version, for no tag of it exists.
**`THIRD-PARTY-LICENSES.txt`** is written by `cmake/KictiumNotices.cmake` at the end of the configure (a deferred
call, so libraries found later or inside a subdirectory are known), from the libraries the configure found
(wxWidgets, OpenCascade, Boost, Python, ngspice, nng, libgit2, curl, Protobuf and the rest, and on Linux GTK,
libsecret, Poppler, Wayland, libspnav, libpng, libjpeg and iconv), from the license files found under `thirdparty/`,
each named by its title line and installed under `third-party/` (sentry-native's only with `KICAD_USE_SENTRY`), and
from entries with a copyright line for the code whose license is only in its source files (3dxware_sdk, glad, lemon,
Sundown, planegcs, the Vulkan Memory Allocator, the AltiumSharp-derived Altium writers and the canvas's bitmap font,
whose license text is installed too; #568), and the two house fonts with their OFL texts. On Windows it adds every
vcpkg port's `share/<port>/copyright`, and on macOS the install appends the bundle's frameworks.
**`LIBRARIES-NOTICE.txt`** is the CC-BY-SA 4.0 credit to the KiCad library team with the exception for designs. Linux
installs them with `NOTICE` and the `LICENSE*` files in `share/doc/kictium/`, and the library notice and
`LICENSE.CC-BY-SA-4.0` beside the stock libraries (`share/kictium/`); macOS installs them into the bundle's
`Contents/Resources/notices` and the offer and `NOTICE` at the root of the disk image; both the Windows installer's
license page and the macOS image read `KICTIUM_INSTALLER_LICENSE_FILE` (also `CPACK_RESOURCE_FILE_LICENSE`), the offer
followed by `NOTICE`. The Help > About "Source code" link (`GetSourceCodeUrl()`) gives the same repository.
A Linux package's list then gets what the build itself says went into it
(`tools/reckless/linked_components.py`, run by `make-debs.sh`): every library the programs need from the system or load
while they run, with its Debian package; every system package whose headers or static libraries the compiler and linker
read, from ninja's dependency log; and every part of `thirdparty/` compiled, each of which must already have an entry or
the package is not made. A macOS or Windows package has no such step yet.

`reckless_kictium_notices` checks the generated files, and `check_kictium_install.py` that an install holds them. Not
verified: the macOS and Windows hooks (no installer or disk-image packaging is in this tree).

## 10. The Linux packages (#1187)

For Ubuntu 24.04 and what is based on it, amd64. One command, from a clean checkout with the build dependencies
(`install-deps.sh`, `dpkg-dev`, and clang 20 or the compiler `CC` and `CXX` name):

```sh
packaging/linux/make-debs.sh                               # configures and builds build/deb, writes its packages/
packaging/linux/test-debs.sh build/deb/packages/*.deb      # in a clean ubuntu:24.04 container; needs Docker
packaging/linux/test-debs-selftest.sh build/deb/packages/kictium_*.deb   # the test fails on broken packages
```

### 10.1 The packages

| Package | Holds | Relation |
|---|---|---|
| `kictium` | the programs, their libraries, fonts, translations, notices | recommends `kictium-libraries`, suggests `kictium-demos` |
| `kictium-demos` | the demonstration projects, each under its own license | |
| `kictium-libraries` | KiCad's stock symbols, footprints and templates | suggests `kictium-3dmodels` |
| `kictium-3dmodels` | KiCad's stock 3D models | |

Everything is under `/usr`, data in `share/kictium`, and no file is one of KiCad's own packages'. No package has a
maintainer script: the desktop, MIME and icon caches are refreshed by the distribution's dpkg triggers.

- **File types** (#1190): the launchers take types of Kictium's own (`application/x-kictium-*`), of which KiCad's are
  declared subclasses, so an installed KiCad stays the default and Kictium is offered under "Open With"; without KiCad,
  Kictium is the default. `xdg-open` outside a desktop environment does not follow subclasses, so there Kictium is
  chosen by hand. The icons shown are KiCad's while KiCad is installed.
- **Version**: the Kictium version (section 5). A build with no `vMAJOR.MINOR` tag behind it is `0.0.N~untagged`,
  which sorts below every release.
- **Dependencies**: `dpkg-shlibdeps` reads them off the binaries. What is loaded or run at run time is listed in
  `make-debs.sh`, each with its reason: ngspice and its code models, Python with `venv` for plug-ins, GTK's SVG loader.
- **Build**: `RelWithDebInfo` with `-O2 -g1`, the configuration CI tests, stripped in the package.
- **Stock libraries**: from `gitlab.com/kicad/libraries` at the commits in `packaging/libraries.pins` (the file
  says how they are chosen), fetched shallow into `~/.cache/kictium/libraries` and installed by their own CMake rules.
- **Source offer** (section 6): `make-debs.sh` configures every time, so the offer names the commit packaged, and
  refuses a tree with uncommitted changes (`--allow-uncommitted` for trials).

### 10.2 What the test proves

Each package's files are only in its own places and its notices are there; `apt-get install` of the packages alone finds
every library, each named in `Depends`, and every run-time dependency works. Then, on the installed programs
(`check_kictium_install.py --run`): every program shows its own window with the file it was given, not a first-run or
error box (the first-run questions are answered in the scratch home first); the About box, read from the screen with
tesseract, gives the Kictium version, the KiCad version it is based on, that it is a modified version the KiCad project
does not endorse, the thanks to KiCad and the GPL version 3 only; and nothing is written in the home directory outside
Kictium's folders, save the fontconfig, Mesa and dconf caches and the recent-files list that every GTK program keeps. The
third-party list names every library the programs need or load, the directories of fonts and the parts of `thirdparty/`.
An install of the program package alone, between two snapshots of the system, makes only its own files and changes only
the package manager's records and the caches dpkg's triggers rebuild. With the library packages the program reads every
stock library.

KiCad 11, from KiCad's own archive (`test-in-container.sh` names the version, in one place), is then installed beside
it: the two share no file; KiCad's board and schematic editors open a project of its own; Kictium opens a project KiCad
wrote and saves it, and KiCad reads the saved files and exports the same positions, drill data and netlist; Kictium runs
in the home that holds KiCad's settings and leaves them as they are; and KiCad still opens its files once Kictium is
removed. No KiCad before 11 reads the formats Kictium writes. A board with a footprint 3D body of its own outline, as an
import from Altium can make, does not open in KiCad (#206), and the release notes must say so. A desktop, asked through
GIO, opens each file type with Kictium when it is alone or KiCad has been removed, with KiCad when both are installed in
either order, with gerbv for Gerber and drill files, and with what the user chose; removal leaves nothing of Kictium.
Without `kictium-demos` a demo of the checkout stands in, so the program package is also tested alone.

Not covered: a simulation, a plug-in run from end to end, a real graphics processor, KDE (tried by hand on 2026-12-31),
and any distribution but `ubuntu:24.04`. The third-party check reads what program files say they need and what the build
read; it cannot see a library loaded by a name computed at run time, code copied into this tree's own files from
elsewhere, or a new file with another license in a directory that already has an entry.

`test-debs-selftest.sh` breaks each of these and holds the test to fail.

### 10.3 CI

The `packages` job of `ci.yml` builds, tests and uploads the packages as artifacts (kept 14 days), once a night on
`reckless/main` and by hand with `packages` on; never on a pull request. It needs a Linux runner whose user can use
Docker, and reaches Ubuntu's and KiCad's archives: where KiCad cannot be fetched, the job fails and says that it says
nothing about the packages. It signs and publishes nothing: releasing is #214.

### 10.4 Open

- About half of the 3D models the stock footprints name do not exist in KiCad's 3D-model library (6,790 of 13,930 at
  the pins, and no more at its newest commit on 2026-12-31).

## 11. The macOS disk image (#1203)

Apple Silicon, macOS 15.0 or later. The `macos-package` job of `.github/workflows/ci.yml`, nightly and by hand, builds
it: the libraries from source through vcpkg (`.github/vcpkg-triplets/arm64-osx-kictium.cmake`), wxWidgets and ngspice as
KiCad's mac builder builds them, all for macOS 15.0, then the program, installed by the tree's own rules.
`packaging/macos/check_macho.py` fails any file that needs a newer macOS or anything outside the application and the
system.

**In the application:** the program, its libraries, the simulator with its code models, KiCad's stock symbols,
footprints, templates and 3D models at the commits in `packaging/libraries.pins` (the ones the Linux packages use), and
the notices; `packaging/macos/third_party.py` writes the third-party list from what the application holds and what
the build read, and fails on anything nothing names. It is signed ad hoc only: not notarized.

**Beside an installed KiCad:** its own bundle identifiers and settings, and it offers itself for KiCad's file types as
an alternate, never as the default.

**Tested** (`packaging/macos/test_dmg.sh`, on the image): under `sandbox-exec`, which refuses the build's folders,
Homebrew and the user's KiCad settings, the command line program runs, ngspice loads its code models and simulates, the
stock symbols and footprints are found, and the 3D engine renders a board with the stock models. Every language of
`translation/pofiles/LINGUAS` has its catalog in the application, and wxWidgets' own catalog (its buttons and error
messages) where wxWidgets has the language, and with German chosen in the settings the command line program reports in
German, a message of wxWidgets' included. **Not tested:** that the editors follow the language of macOS while the
setting is left at its default.

On a Mac without a battery (a CI machine) the board and schematic editors also open a file in their windows. A job of
the runner is in a security session of its own, which has no window server, so the test starts them in the login
session, through a temporary LaunchAgent of the run's, with a copy of the application on the internal disk. On a Mac
with a battery, which somebody may be using, no window is opened and the run says so. **The 3D viewer's window is not
tested:** only a click opens it.

**Fonts:** the application's fontconfig reads the system's, the machine's and the user's font folders, and those of the
fonts macOS downloads on request (`com_apple_MobileAsset_Font7` and `Font8` under `/System/Library/AssetsV2`, as
Homebrew's does). No downloaded font was on the Macs it was built on, so those two folders are not tested.

**Demonstration projects** are not in the application: they are an archive of their own, `kictium-demos`, with their
licenses. Without them the program leaves Open Demo Project out of the File menu; a demo is opened as any project is.

**Python** is not in the application. Scripts and plugins that need it use the Python 3 found on the Mac. Without one,
Preferences > Plugins says "No valid Python interpreter chosen; external Python plugins will not be available", and
everything else works. A Mac without Apple's Command Line Tools has a placeholder at `/usr/bin/python3` whose only
effect is to ask to install them: the program does not run it there (`xcode-select -p` fails), and takes it for no
interpreter.

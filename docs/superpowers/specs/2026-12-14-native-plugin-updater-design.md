# Native Plugin Updater — Design

Date: 2026-12-14
Status: Approved

## Intent

The "Update plugins" entry (main menu and Explorer) currently runs an
external script: `update-parsers.ps1` on Windows and an embedded
`update-parsers.sh` via `sh -c` on Linux/macOS. Replace the whole
feature with a native C++ implementation, and replace the scrolling
console log with a single progress bar. The entry updates three
components — lux, yt-dlp and the plugin bundle (`plugins.zip`) — and that
behavior stays the same.

## Findings / Constraints

- `Utils::updateParser()` calls `Dialogs::consoleDialog()`, which runs a
  `QProcess` and appends its merged output to a `ListView`. The console
  dialog is used by nothing else.
- The scripts update, in order: lux (platform archive from
  `iawia002/lux`), yt-dlp (single binary from `yt-dlp/yt-dlp`), and
  `plugins.zip` from `coslyk/moonplayer-plugins`. Versions are stored in
  `version-lux.txt`, `version-yt-dlp.txt`, `version-plugins.txt` under
  `userResourcesPath()`; the scripts treat any difference between the
  stored tag and the latest release tag as "update".
- The current lux asset names in the scripts are stale (`macOS_64-bit`,
  `macOS_ARM64`, `Linux_i386`, ...). Current releases use
  `lux_<ver>_Darwin_x86_64.tar.gz` / `Linux_x86_64.tar.gz` /
  `Windows_x86_64.zip`, etc. The native updater selects assets from the
  release's asset list by platform/architecture suffix instead of
  hard-coding names.
- Linux/macOS lux assets are `.tar.gz`; Windows assets are `.zip`.
  yt-dlp publishes both a Python zipapp (`yt-dlp`) and standalone
  executables: `yt-dlp.exe` / `yt-dlp_x86.exe` / `yt-dlp_arm64.exe` on
  Windows, `yt-dlp_macos` (universal) on macOS, and `yt-dlp_linux` /
  `yt-dlp_linux_aarch64` / `yt-dlp_linux_armv7l` on Linux. The old
  script always downloaded the zipapp on Unix, which needs a system
  Python 3 — macOS no longer ships one. Plugins ship as `plugins.zip`.
- Qt 6.12 is used. `QZipReader` exists in QtCore private headers; the
  Debian build already depends on `qt6-base-private-dev`, and MSYS2 Qt
  ships the headers. zlib development files are available on all build
  targets (Qt itself links zlib). The project is C++14 with
  `QT_NO_CAST_FROM_ASCII`.
- `NetworkAccessManager::instance()` already applies the user's proxy
  settings and a default User-Agent, but requests use
  `ManualRedirectPolicy`, so redirects must be followed explicitly.
- No test framework exists in this repo; verification is build +
  manual runtime checks.

## Approaches Considered

1. **Native updater + overall progress dialog (chosen)** — a new
   `Updater` C++ singleton drives a new QML dialog with one progress bar
   and a status line. Zip extraction via `QZipReader`, tar.gz via zlib.
   Scripts and `ConsoleDialog` are deleted.
2. **Native updater + per-component progress rows** — same backend, but
   the dialog shows one bar per component. Rejected by the user: the
   sequential execution means most rows sit idle; a single overall bar
   is easier to read.
3. **Keep the console dialog and add a progress bar above it** —
   rejected: the console output is script noise; the feature should be
   fully native and the console machinery would stay alive only for it.
4. **Shell out to `tar`/`unzip`/PowerShell from C++** — rejected: it is
   exactly the external-script dependency the user wants removed.
5. **Vendor a third-party zip/tar library** — rejected: `QZipReader` +
   zlib cover both formats without adding vendored code; zlib is already
   a transitive dependency of Qt.

## Behavior

- Triggering "Update plugins" opens a modal progress dialog immediately.
  The dialog cannot be closed while the update runs, matching the old
  console dialog (which only enabled its close button on completion).
- The three components are processed sequentially: check latest release
  via `https://api.github.com/repos/<repo>/releases/latest`, compare
  `tag_name` with `version-<id>.txt`, and if different download and
  install.
- Progress is one overall bar across all three components (one third
  each). During checks and extraction the bar shows the indeterminate
  animation; during a download it shows the determinate percentage,
  including that component's share of the overall bar.
- The status line names the current phase and component, e.g.
  "Checking lux for updates…", "Downloading yt-dlp… 42%",
  "Extracting plugins…", "lux is up to date".
- On success: "Finished. You need to restart MoonPlayer to load the new
  plugins." If nothing needed updating: "All components are up to date."
  The close button becomes available in both cases.
- On any network/archive error: processing stops, the error is shown in
  the dialog, and the close button becomes available. The partially
  updated state is left in place (same as the scripts).
- No cancellation support (the scripts had none either).
- GitHub is used directly (the old PowerShell fastgit mirror has been
  defunct for years); the app's proxy settings are honored.
- Existing `version-*.txt` files are read/written with the same names
  and trimmed content, so the updater is compatible with a previous
  script-based install.

## Design

### C++: `Updater` (`src/updater.h`, `src/updater.cpp`)

QML singleton (`QML_ELEMENT`, `QML_SINGLETON`) with:

- `Q_PROPERTY(bool running)`, `Q_PROPERTY(bool indeterminate)`,
  `Q_PROPERTY(int progress /*0-100*/)`,
  `Q_PROPERTY(QString statusText)`.
- `Q_INVOKABLE void start()`; ignored if already running.
- Signals `started()` and `finished(bool success)` in addition to the
  property change signals.

Flow per component (index `i` of 3):

1. `indeterminate = true`; status "Checking `<name>` for updates…";
   GET the GitHub API URL through
   `NetworkAccessManager::instance()`.
2. Parse `tag_name` and the `assets` array with `QJsonDocument`.
3. Read `version-<id>.txt` (trimmed; decode UTF-16LE/BE and UTF-8 byte
   order marks — Windows PowerShell 5.1 wrote these files as UTF-16LE).
   Equal tag → status "`<name>` is up to date", set
   `progress = (i+1)*100/3`, next component.
4. Otherwise select the asset:
   - lux: match `lux_*_<suffix>` where suffix is chosen from
     `QSysInfo::currentCpuArchitecture()`:
     Windows `x86_64|i386|arm64|arm` → `Windows_x86_64.zip`,
     `Windows_i386.zip`, `Windows_arm64.zip`, `Windows_armv6.zip`;
     macOS `x86_64|arm64` → `Darwin_x86_64.tar.gz`,
     `Darwin_arm64.tar.gz`; Linux `x86_64|i386|arm64|arm` →
     `Linux_x86_64.tar.gz`, `Linux_i386.tar.gz`, `Linux_arm64.tar.gz`,
     `Linux_armv6.tar.gz`.
   - yt-dlp: standalone executable by platform/architecture —
     Windows `x86_64|i386|arm64` → `yt-dlp.exe`, `yt-dlp_x86.exe`,
     `yt-dlp_arm64.exe`; macOS → `yt-dlp_macos` (universal2); Linux
     `x86_64|arm64|arm` → `yt-dlp_linux`, `yt-dlp_linux_aarch64`,
     `yt-dlp_linux_armv7l`. Other architectures fall back to the
     `yt-dlp` zipapp, which (as before) requires a system Python 3.
   - plugins: asset named `plugins.zip`.
   If no asset matches, fail with a clear error.
5. Download `browser_download_url` to
   `<temp>/moonplayer-update/<asset name>`, following up to 5
   HTTP redirects (GitHub redirects release downloads to
   `objects.githubusercontent.com`). `downloadProgress` drives
   `progress = (i + received/total) * 100/3`. If the total is unknown,
   report indeterminate.
6. Install (indeterminate while extracting):
   - lux: unzip the archive's `lux.exe`/`lux` and copy over
     `userResourcesPath()/lux`; on Unix also `chmod +x`
     (`QFile::setPermissions`).
   - yt-dlp: move the downloaded file over
     `userResourcesPath()/yt-dlp[.exe]`; executable bit on Unix.
   - plugins: unzip `plugins.zip` into
     `userResourcesPath()/plugins`, creating it and overwriting existing
     files. Stale plugin files are not deleted (same as `unzip -o`).
   - Then write the tag to `version-<id>.txt`.
7. After the third component: status success message, `running = false`,
   `emit finished(true)`.

Implementation notes:

- Downloads write to the temp directory, then install by copy/rename, so
  a failed download never overwrites a working tool.
- Zip: `QZipReader::fileInfoList()` + `extractAll()`. Validate every
  entry path first (no absolute paths, no `..`) and reject the archive
  otherwise. If `isReadable()` is false or a write fails, report an
  error.
- tar.gz: `gzopen`/`gzread` from zlib over 512-byte blocks. Support
  ustar regular files and directories, the `prefix` field, GNU long-name
  entries (`L`), and pax `path=` records (`x`); skip other entry types
  (symlinks, devices). Downward path validation as for zip. Create
  directories as needed and apply `mode & 0111` to files on Unix.
- All work happens on the GUI thread; network is asynchronous and the
  archives are small enough that synchronous extraction is acceptable.
- On Windows, remove the destination file before renaming over it.
- Error strings come from `QNetworkReply::errorString()` / archive
  status and are shown verbatim in the dialog.

### QML: `UpdateDialog.qml`

- New dialog modeled on the existing `ConsoleDialog` chrome (same title
  row and close-button styling), width 600, height about 180, `modal`,
  `closePolicy: Popup.NoAutoClose`.
- Content: `ColumnLayout` with a wrapping status `Label` and a
  `ProgressBar` bound to `Updater.progress` with
  `indeterminate: Updater.indeterminate`.
- Close button is hidden while `Updater.running`, visible afterwards.
- Opens on `Updater.started`; the menu action and the Explorer link call
  `Updater.start()`.
- Errors are shown in the status label (red when `finished(false)`).

### Cleanup

- Delete `src/scripts/update-parsers.sh` and
  `src/scripts/update-parsers.ps1`, `src/resources_qt6.qrc`, and
  `src/qml/ConsoleDialog.qml`.
- Remove the console-dialog API from `Dialogs` (`m_process`,
  `m_consoleOutputs`, `consoleDialog()`, console signals and the
  `QProcess` include). `Dialogs` keeps message, selection and text-input
  dialogs.
- Remove `Utils::updateParser()`; `Utils` keeps its other methods.
- `src/CMakeLists.txt`: add `updater.cpp` to sources, add
  `UpdateDialog.qml` / remove `ConsoleDialog.qml` from `QML_FILES`,
  remove `resources_qt6.qrc` from `qt_add_executable`, link
  `Qt6::CorePrivate` and add `find_package(ZLIB REQUIRED)` +
  `ZLIB::ZLIB` to the link libraries.
- `CMakeLists.txt` (root): add `find_package(ZLIB REQUIRED)`.
- `scripts/deploy-windows.sh`: drop the `update-parsers.ps1` copy line.
- `debian/control`: add `zlib1g-dev` to `Build-Depends` (header/CMake
  availability; runtime `libz` already ships via Qt dependencies).
- `src/l10n/zh_CN.ts`: lupdate adds the new strings during the build;
  fill in Chinese translations for them.

## Decisions Made With the User

- All three components (lux, yt-dlp, plugins) become native; no part of
  the update flow keeps using the external scripts.
- Progress display: one overall progress bar with a status line
  (option A), not one bar per component.
- Native extraction only: `QZipReader` for zip and zlib for tar.gz; no
  shelling out to `tar`/`unzip`/PowerShell.
- yt-dlp on Unix switches from the Python zipapp to standalone
  executables (macOS universal, Linux by architecture), accepting the
  larger download; unsupported architectures keep the zipapp fallback.
- Version-file compatibility (settled after design review): the updater
  detects UTF-16LE/BE and UTF-8 BOMs when reading `version-*.txt`, so
  the first native run on an old Windows install does not re-download
  everything; new writes are UTF-8.
- Verification scope (settled after design review): no new CI. The
  tar.gz extractor is exercised during development with a real lux
  tarball through a temporary, uncommitted harness; CI keeps its
  existing Windows + Ubuntu compile coverage (no macOS job).

## Verification

- Build with the existing MSYS2 Ninja build directory:
  `PATH="/c/msys64/ucrt64/bin:$PATH" C:/msys64/ucrt64/bin/cmake.exe --build build`.
- Manual run on Windows: menu → "Update plugins"; the dialog opens,
  shows checking/downloading/extracting phases with a moving bar, and
  finishes with the restart note. `%LOCALAPPDATA%\MoonPlayer` gains
  updated `lux.exe`, `yt-dlp.exe`, `plugins/` and `version-*.txt` files.
- Repeat immediately: all three report up to date and the bar completes.
- Error path: temporarily disconnect the network (or point the request
  at an invalid host) and confirm the dialog shows the error and the
  close button appears.
- Restart MoonPlayer and confirm the Explorer lists the downloaded
  plugins (no "No plugins found" message).
- The tar.gz extractor is exercised during development on Windows with
  a real lux release tarball through a temporary, uncommitted harness
  (it is platform-independent code). CI (Windows + Ubuntu; no macOS job)
  provides compile coverage only.

## Left to the Builder

- Exact tar block parsing details (GNU long names, pax records) and
  whether symlink entries need skipping; archive contents are trusted
  release artifacts, but path validation is required.
- Precise wording/translation of status strings (Chinese translations
  in `zh_CN.ts`).
- Whether to add a network timeout and its value.
- Whether `finished(true)` should auto-close the dialog (current plan:
  no, show the restart note until the user closes it).

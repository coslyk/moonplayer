# Native Plugin Updater — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace MoonPlayer's external update scripts with a native C++ updater for lux, yt-dlp and the plugin bundle, shown as one overall progress bar.

**Architecture:** A new `Updater` QML singleton drives a sequential state machine: GitHub latest-release check → asset download → native install (zip via `QZipReader`, tar.gz via zlib). A new `UpdateDialog.qml` renders one overall progress bar with a status line. The old scripts, `ConsoleDialog` and `Utils::updateParser()` are removed.

**Tech Stack:** C++14, Qt 6 (Core/Qml/Quick/Gui/Network), zlib, CMake + Ninja (MSYS2 UCRT64 on Windows), QML (Qt Quick Controls 2).

**Spec:** `docs/superpowers/specs/2026-12-14-native-plugin-updater-design.md`

## Global Constraints

- `QT_NO_CAST_FROM_ASCII` is defined project-wide: wrap every literal in
  `QStringLiteral(...)`, `QByteArrayLiteral(...)`, `QLatin1String(...)` or
  `QLatin1Char(...)`.
- New source files carry the GPL header copied verbatim from existing
  files (Copyright 2013-2020 Yikun Liu <cos.lyk@gmail.com>).
- Native only: no `QProcess`, `system()` or external tools anywhere in
  the update path.
- Components and order: `lux` (`iawia002/lux`), `yt-dlp`
  (`yt-dlp/yt-dlp`), `plugins` (`coslyk/moonplayer-plugins`).
- Version files: `userResourcesPath()/version-lux.txt`,
  `version-yt-dlp.txt`, `version-plugins.txt`; trimmed tag contents.
  Reading accepts UTF-16LE/BE and UTF-8 BOMs; writing is UTF-8.
- Latest-release API: `https://api.github.com/repos/<repo>/releases/latest`;
  parse `tag_name` and `assets[]` (`name`, `browser_download_url`).
- Download redirects: follow up to 5 (GitHub release downloads redirect
  to `objects.githubusercontent.com`).
- Progress: one overall bar, three equal thirds; per-component download
  progress fills its third. Checking and installing set the bar
  indeterminate.
- New build dependencies only: zlib (`find_package(ZLIB REQUIRED)`,
  `ZLIB::ZLIB`) and QtCore private includes (`QZipReader`).
- `debian/control` changes only by adding `zlib1g-dev` to `Build-Depends`.
- Build command (Git Bash, repo root; `build/` already exists with
  Ninja + Debug). Do not build while MoonPlayer is running:
  `PATH="/c/msys64/ucrt64/bin:$PATH" C:/msys64/ucrt64/bin/cmake.exe --build build`
- No test framework may be added. Verification is the build, a temporary
  uncommitted harness for archive extraction, and manual GUI checks
  marked **[manual]**.
- CMake raises the effective standard via Qt 6, but write C++14-safe
  code (no C++17-only syntax).

## Review Focus

Failure modes most likely to bite a user, each pinned to the task that
owns the code:

1. Old Windows version files are UTF-16LE (PowerShell 5.1) → without BOM
   handling every first update re-downloads all three components
   (Task 4, manual compatibility check).
2. GitHub release downloads answer 302 → the updater must follow the
   redirect and still report progress (Task 2, manual end-to-end).
3. Archive entries with absolute paths or `..` → must be rejected
   before any file is written (Task 1, traversal harness check).
4. Real lux tarballs use ustar/prefix/possibly pax long names → a naive
   512-byte parser fails on the actual release asset (Task 1, checksum
   harness check).
5. A failed/interrupted download must not clobber the working lux or
   yt-dlp binary → destination is only modified after a complete
   download and successful extraction (Task 2 manual error-path check;
   code review of the temp-download flow).

---

### Task 1: Archive extraction and build dependencies

**Files:**
- Create: `src/archiveExtractor.h`
- Create: `src/archiveExtractor.cpp`
- Modify: `CMakeLists.txt` (root, after `find_package(MPV REQUIRED)`)
- Modify: `src/CMakeLists.txt`
- Modify: `debian/control`

**Interfaces:**
- Consumes: nothing.
- Produces:
  ```cpp
  namespace ArchiveExtractor {
  bool extractZip(const QString& archivePath, const QString& destinationDir,
                  QString* errorMessage);
  bool extractTarGz(const QString& archivePath, const QString& destinationDir,
                    QString* errorMessage);
  }
  ```
  Both create `destinationDir` and parents as needed, overwrite existing
  files, skip symlinks/special entries, and return `false` with a
  technical English message in `*errorMessage` on any failure.

- [ ] **Step 1: Create `src/archiveExtractor.h`**

GPL header, then `#ifndef ARCHIVEEXTRACTOR_H` guard, `#include <QString>`,
the namespace and the two declarations above.

- [ ] **Step 2: Implement zip extraction in `src/archiveExtractor.cpp`**

Include `<QtCore/private/qzipreader_p.h>`. A shared static helper
`isSafeRelativePath(const QString&)` must reject (before any write):
empty paths, absolute paths, drive letters (`C:`), and any path component
equal to `..`; treat `\` like `/` while checking. Then:

```cpp
QZipReader reader(archivePath);
if (!reader.isReadable()) { /* "Cannot open archive \"%1\"." */ }
const QList<QZipReader::FileInfo> entries = reader.fileInfoList();
for (const auto& entry : entries)
    if (!isSafeRelativePath(entry.filePath)) { /* "Unsafe archive path: %1" */ }
QDir().mkpath(destinationDir);
for (const auto& entry : entries) {
    const QString full = QDir(destinationDir).filePath(entry.filePath);
    if (entry.isDir) { QDir().mkpath(full); continue; }
    if (entry.isSymLink) continue;
    QDir().mkpath(QFileInfo(full).absolutePath());
    QFile file(full);
    if (!file.open(QIODevice::WriteOnly)) { /* "Failed to create \"%1\"." */ }
    const QByteArray data = reader.fileData(entry.filePath);
    if (file.write(data) != data.size()) { /* "Failed to write \"%1\"." */ }
    file.close();
#ifndef Q_OS_WIN
    if (entry.permissions & 0111)
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                            QFile::ReadGroup | QFile::ExeGroup |
                            QFile::ReadOther | QFile::ExeOther);
#endif
}
```

Validate the whole entry list before writing anything.

- [ ] **Step 3: Implement tar.gz extraction in `src/archiveExtractor.cpp`**

Decompress in memory with zlib rather than `gzopen` (avoids Windows
path-encoding issues; the largest archive, lux, is ~23 MB uncompressed):

1. Read the archive with `QFile::readAll()`.
2. `inflateInit2(&stream, 15 + 32)` (auto-detects gzip/zlib), feed the
   input buffer, append each output chunk to a `QByteArray` until
   `Z_STREAM_END`. Any `Z_BUF_ERROR`, early `avail_in == 0`, or other
   error means "Invalid or truncated tar.gz archive."; `inflateEnd`
   on every path.
3. Parse 512-byte blocks from the decompressed buffer. Field offsets:
   name 0/100, mode 100/8 (octal), size 124/12 (octal), typeflag 156/1,
   prefix 345/155. A name is `prefix + "/" + name` when prefix is
   non-empty; strip at the first `\0`. Data starts after the header and
   occupies `((size + 511) / 512) * 512` bytes including padding.
4. Entry handling:
   - two consecutive zero blocks (or end of buffer) → stop;
   - `'0'`, `'\0'`, `'7'` → regular file: validate with
     `isSafeRelativePath`, create parent dirs, write `size` bytes;
     on non-Windows apply executable bits when `mode & 0111`;
   - `'5'` → `QDir().mkpath`;
   - `'L'` → remember the data (NUL-trimmed) as the next entry's name;
   - `'K'` → skip data;
   - `'x'` → parse pax records (`<len> <key>=<value>\n`) and remember
     `path=` for the next entry;
   - `'g'`, links (`'1'`, `'2'`) and other types → skip data.
   Clear the remembered long name/pax path after consuming a
   regular-file or directory entry.
5. Any short header block before the terminator, or a header whose size
   runs past the buffer, is "Invalid or truncated tar.gz archive."

- [ ] **Step 4: Root CMake — add zlib**

After `find_package(MPV REQUIRED)` in `CMakeLists.txt`:

```cmake
find_package(ZLIB REQUIRED)
```

- [ ] **Step 5: `src/CMakeLists.txt` — private includes, source and link**

- Add `include_directories(${Qt6Core_PRIVATE_INCLUDE_DIRS})` next to the
  existing `include_directories(${Qt6Gui_PRIVATE_INCLUDE_DIRS})`.
- Add `archiveExtractor.cpp` to `SOURCE_FILES` (keep the list
  alphabetical, e.g. next to `application.cpp`).
- Add `ZLIB::ZLIB` to the `target_link_libraries(${PROJECT_NAME} PRIVATE
  ...)` list.

- [ ] **Step 6: `debian/control` — build dependency**

Add `zlib1g-dev` to the `Build-Depends` line (after `qt6-base-private-dev`).

- [ ] **Step 7: Build**

Run: `PATH="/c/msys64/ucrt64/bin:$PATH" C:/msys64/ucrt64/bin/cmake.exe --build build`
Expected: configures ZLIB, compiles `archiveExtractor.cpp` with no new
warnings, links successfully.

- [ ] **Step 8: Create the temporary extraction harness**

Work outside the repo. In Git Bash:

```bash
export SCRATCH=/c/Users/yikun/AppData/Local/Temp/moonplayer-archive-test
mkdir -p "$SCRATCH"
```

Create `$SCRATCH/main.cpp`:

```cpp
#include <QCoreApplication>
#include <QDebug>
#include "archiveExtractor.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    if (argc != 4)
        return 2;
    const QString mode = QString::fromLocal8Bit(argv[1]);
    QString error;
    const bool ok = mode == QStringLiteral("zip")
        ? ArchiveExtractor::extractZip(QString::fromLocal8Bit(argv[2]),
                                       QString::fromLocal8Bit(argv[3]), &error)
        : ArchiveExtractor::extractTarGz(QString::fromLocal8Bit(argv[2]),
                                         QString::fromLocal8Bit(argv[3]), &error);
    if (!ok)
        qCritical().noquote() << error;
    return ok ? 0 : 1;
}
```

Compile it (the second include is needed for `<QtCore/private/...>`):

```bash
export PATH="/c/msys64/ucrt64/bin:$PATH"
QTINC=/c/msys64/ucrt64/include/qt6
QTVER=$(basename "$(ls -d $QTINC/QtCore/6.*/)")
g++ -std=c++14 -DQT_NO_CAST_FROM_ASCII \
  -I/c/Users/yikun/Develop/moonplayer/src -I"$QTINC" -I"$QTINC/QtCore/$QTVER" \
  "$SCRATCH/main.cpp" /c/Users/yikun/Develop/moonplayer/src/archiveExtractor.cpp \
  $(pkg-config --cflags --libs Qt6Core) -lz -o "$SCRATCH/test_extract.exe"
```

- [ ] **Step 9: Harness — zip extraction**

```bash
cd "$SCRATCH"
curl -sL -o plugins.zip https://github.com/coslyk/moonplayer-plugins/releases/download/continuous-2022-01-30/plugins.zip
./test_extract.exe zip plugins.zip out-zip
ls out-zip          # expect bilibili.js iqiyi.js youtube.js
```

- [ ] **Step 10: Harness — tar.gz extraction against the real lux asset**

```bash
cd "$SCRATCH"
curl -sL -o lux.tar.gz https://github.com/iawia002/lux/releases/download/v0.24.1/lux_0.24.1_Linux_x86_64.tar.gz
./test_extract.exe tar lux.tar.gz out-tar
ls -l out-tar/lux
mkdir -p out-tar-ref && tar -xzf lux.tar.gz -C out-tar-ref
sha256sum out-tar/lux out-tar-ref/lux
```
Expected: both SHA-256 sums identical.

- [ ] **Step 11: Harness — unsafe path rejection**

```bash
cd "$SCRATCH"
mkdir -p dir && touch evil.txt
tar -czPf evil.tar.gz -C dir ../evil.txt
tar -tzf evil.tar.gz          # shows ../evil.txt
./test_extract.exe tar evil.tar.gz out-evil; echo "exit=$?"
```
Expected: exit 1, an "Unsafe archive path" error, and no file outside
`out-evil`. Then delete `$SCRATCH` (harness is not committed).

- [ ] **Step 12: Commit**

```bash
git add CMakeLists.txt debian/control src/CMakeLists.txt src/archiveExtractor.h src/archiveExtractor.cpp
git commit -m "Add native zip/tar.gz archive extraction"
```

---

### Task 2: Updater, progress dialog and wiring

**Files:**
- Create: `src/updater.h`
- Create: `src/updater.cpp`
- Create: `src/qml/UpdateDialog.qml`
- Modify: `src/CMakeLists.txt` (source list and `QML_FILES`)
- Modify: `src/qml/main.qml` (dialog instance and menu action)
- Modify: `src/qml/Explorer.qml` (link action)

**Interfaces:**
- Consumes: `ArchiveExtractor::extractZip`, `ArchiveExtractor::extractTarGz`
  (Task 1); `NetworkAccessManager::instance()` from `accessManager.h`;
  `userResourcesPath()` from `platform/paths.h`.
- Produces: QML singleton `Updater` with properties `running` (bool),
  `indeterminate` (bool), `progress` (int 0-100), `statusText` (QString),
  `errorText` (QString); method `start()`; signals `started()`,
  `finished(bool success)` plus the property notify signals. The dialog
  opens itself on `started`.

- [ ] **Step 1: Create `src/updater.h`**

GPL header, guard, includes `<QObject>`, `<QJsonObject>`, `<QList>`,
`<QString>`, `<QUrl>`, `<QtQml/qqml.h>`, `<functional>`, plus
`class QFile;` and `class QNetworkReply;` forward declarations. Exact
public shape:

```cpp
class Updater : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool indeterminate READ indeterminate NOTIFY indeterminateChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)

public:
    explicit Updater(QObject* parent = nullptr);
    Q_INVOKABLE void start();

    bool running() const { return m_running; }
    bool indeterminate() const { return m_indeterminate; }
    int progress() const { return m_progress; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }

signals:
    void started();
    void finished(bool success);
    void runningChanged();
    void indeterminateChanged();
    void progressChanged();
    void statusTextChanged();
    void errorTextChanged();

private:
    struct Component {
        QString id;           // "lux", "yt-dlp", "plugins"
        QString repo;         // GitHub "owner/name"
    };
    struct ReleaseAsset {
        QString name;
        QUrl url;
    };

    void checkComponent(int index);
    void onReleaseInfo(class QNetworkReply* reply);
    void downloadAsset();
    void onDownloadFinished();
    void installCurrent();
    void finishSuccess();
    void fail(const QString& error);
    void fetch(const QUrl& url, std::function<void(class QNetworkReply*)> handler,
               int redirectsLeft = 5);
    void setIndeterminate(bool value);
    void setProgress(int value);
    void setStatus(const QString& text);
    int currentBaseProgress() const;

    QList<Component> m_components;
    QList<ReleaseAsset> m_assets;
    QList<ReleaseAsset> parseAssets(const QJsonObject& release) const;
    ReleaseAsset selectAsset(const Component& component) const;
    QString versionFilePath(const QString& id) const;
    static QString readVersionFile(const QString& path);
    static bool writeVersionFile(const QString& path, const QString& tag);
    bool installLux(const QString& archivePath);
    bool installYtdlp(const QString& downloadedPath);
    bool installPlugins(const QString& archivePath);

    bool m_running;
    bool m_indeterminate;
    int m_progress;
    QString m_statusText;
    QString m_errorText;
    int m_componentIndex;
    QString m_latestTag;
    QString m_assetName;
    QUrl m_assetUrl;
    QString m_tempDir;
    QString m_downloadPath;
    QFile* m_downloadFile;
    QNetworkReply* m_downloadReply;
    int m_downloadRedirects;
    int m_lastPercent;
    bool m_anyUpdated;
};
```

- [ ] **Step 2: Implement version-file helpers in `src/updater.cpp`**

- `versionFilePath(id)` → `userResourcesPath() + "/version-" + id + ".txt"`.
- `readVersionFile`: read all bytes; if they start with `\xFF\xFE`
  decode the rest with `QStringDecoder(QStringConverter::Utf16LE)`,
  `\xFE\xFF` → Utf16BE, `\xEF\xBB\xBF` → UTF-8 without the BOM;
  otherwise UTF-8. Return `.trimmed()`.
- `writeVersionFile`: `QDir().mkpath` the parent, open WriteOnly, write
  `tag.toUtf8() + '\n'`; return false on any failure.

- [ ] **Step 3: Implement checking, asset selection and download**

- Constructor initializes flags to false/0 and builds
  `m_components = {{"lux", "iawia002/lux"}, {"yt-dlp", "yt-dlp/yt-dlp"},
  {"plugins", "coslyk/moonplayer-plugins"}}` with `QStringLiteral`.
- `start()`: ignore if running; reset progress/error/`m_anyUpdated`;
  set `m_running = true`; `m_tempDir = QStandardPaths::writableLocation(
  QStandardPaths::TempLocation) + "/moonplayer-update"`, remove it
  recursively, `mkpath` it; emit `started()`; `checkComponent(0)`.
- `fetch(url, handler, redirectsLeft)`: request via
  `NetworkAccessManager::instance()->get()`, set
  `request.setTransferTimeout(60000)`; on `finished`, if status is
  300-399 and a valid `RedirectionTargetAttribute` exists and
  `redirectsLeft > 0`, resolve it against `reply->url()`, `deleteLater`
  and recurse; otherwise call `handler(reply)` then `deleteLater`.
- `checkComponent(index)`: if `index >= 3` call `finishSuccess()`;
  otherwise set indeterminate, status `Checking %1 for updates…`,
  `fetch("https://api.github.com/repos/" + repo + "/releases/latest",
  onReleaseInfo)`.
- `onReleaseInfo`: non-200/error → `fail(tr("Cannot get the latest
  version of %1.").arg(id))`; parse JSON, require non-empty `tag_name`;
  fill `m_assets` from `assets[]`; if `readVersionFile(...) == tag`, set
  status `%1 is up to date.`, set progress to
  `(index + 1) * 100 / 3`, call `checkComponent(index + 1)`; otherwise
  `selectAsset`, store tag/name/url, `downloadAsset()`.
- `selectAsset`:
  - lux: suffix from `QSysInfo::currentCpuArchitecture()` —
    Windows `x86_64|i386|arm64|arm` → `Windows_x86_64.zip`,
    `Windows_i386.zip`, `Windows_arm64.zip`, `Windows_armv6.zip`;
    macOS `x86_64|arm64` → `Darwin_x86_64.tar.gz`, `Darwin_arm64.tar.gz`;
    Linux `x86_64|i386|arm64|arm` → `Linux_x86_64.tar.gz`,
    `Linux_i386.tar.gz`, `Linux_arm64.tar.gz`, `Linux_armv6.tar.gz`.
    Match an asset whose name starts with `lux_` and ends with
    `_` + suffix.
  - yt-dlp: preferred name by architecture (Windows `yt-dlp.exe`,
    `yt-dlp_x86.exe`, `yt-dlp_arm64.exe`; macOS `yt-dlp_macos`; Linux
    `yt-dlp_linux`, `yt-dlp_linux_aarch64`, `yt-dlp_linux_armv7l`;
    other Linux → `yt-dlp`); if absent, fall back to `yt-dlp`
    (`yt-dlp.exe` on Windows).
  - plugins: exactly `plugins.zip`.
  - No match → return an empty `ReleaseAsset`; `onReleaseInfo` then calls
    `fail(tr("No download available for this platform."))`.
- `downloadAsset()`: `m_downloadPath = m_tempDir + "/" + m_assetName`;
  reset redirect counter and last percent; open `m_downloadFile`
  WriteOnly; set indeterminate false; start a `QNetworkReply`; on
  `readyRead` write `readAll()`; on `downloadProgress(received, total)`
  with `total > 0`, compute `percent = received * 100 / total` and when
  it changes set progress
  `base + int(received * 100.0 / (3.0 * total))` and status
  `Downloading %1… %2%`; with `total <= 0` set indeterminate.
  `onDownloadFinished` handles 3xx (close/remove the partial file,
  increment the counter, restart with the resolved URL), writes the
  remaining bytes, closes the file, checks `reply->error()` and a final
  status of 200 (otherwise `fail(tr("Network error: %1").arg(...))`),
  then `installCurrent()`.

- [ ] **Step 4: Implement installation per component**

- `installCurrent()`: indeterminate, status `Installing %1…`; dispatch:
  - `installLux`: extract into `m_tempDir + "/extract-lux"` with zip or
    tar.gz based on `m_assetName.endsWith(".zip")`; find `lux` or
    `lux.exe` under it with `QDirIterator`; remove
    `userResourcesPath() + "/" + foundName` then `QFile::copy` it there;
    on non-Windows set executable permissions on the destination.
  - `installYtdlp`: destination is `userResourcesPath() + "/yt-dlp.exe"`
    on Windows, `+ "/yt-dlp"` elsewhere; remove then `QFile::copy`;
    executable bit on non-Windows.
  - `installPlugins`: `ArchiveExtractor::extractZip(m_downloadPath,
    userResourcesPath() + "/plugins", &error)`.
  On failure: `fail(tr("Failed to install %1: %2").arg(id, error))`.
  On success: write the version file (log a `qWarning` and continue if
  it fails), set `m_anyUpdated = true`, set progress to
  `(index + 1) * 100 / 3`, `checkComponent(index + 1)`.
- `finishSuccess()`: indeterminate false, progress 100; status is
  `Finished. You need to restart MoonPlayer to load the new plugins.`
  when `m_anyUpdated`, else `All components are up to date.`;
  `m_running = false`; emit `runningChanged()` and `finished(true)`;
  remove `m_tempDir` recursively.
- `fail(error)`: set `m_errorText`, emit `errorTextChanged`; stop and
  delete the download file/reply if present; indeterminate false;
  `m_running = false`; emit `runningChanged()` and `finished(false)`;
  remove `m_tempDir` recursively. Keep the last status text.
- Setters emit only on change. `currentBaseProgress()` returns
  `m_componentIndex * 100 / 3`.

- [ ] **Step 5: CMake — add the new sources**

Add `updater.cpp` to `SOURCE_FILES` and `qml/UpdateDialog.qml` to
`QML_FILES` in `src/CMakeLists.txt` (keep the list alphabetical).

- [ ] **Step 6: Create `src/qml/UpdateDialog.qml`**

```qml
import QtQuick 2.7
import QtQuick.Controls 2.3
import QtQuick.Layouts 1.3
import com.github.coslyk.moonplayer 1.0

Dialog {
    id: updateDialog

    width: 600
    height: 220
    modal: true
    closePolicy: Popup.NoAutoClose

    header: RowLayout {
        Label {
            text: qsTr("Update plugins")
            font.pointSize: 16
            font.bold: true
            Layout.fillWidth: true
            Layout.topMargin: 16
            Layout.leftMargin: 16
        }
        Button {
            visible: !Updater.running
            implicitWidth: 16
            implicitHeight: 16
            Layout.topMargin: 16
            Layout.rightMargin: 16
            background: Rectangle { color: SkinColor.closeButton; radius: 8; anchors.fill: parent }
            onClicked: updateDialog.close()
        }
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            wrapMode: Text.WordWrap
            text: Updater.statusText
        }

        Label {
            visible: Updater.errorText.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            wrapMode: Text.WordWrap
            color: "#fa564d"
            text: Updater.errorText
        }

        ProgressBar {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            from: 0
            to: 100
            value: Updater.progress
            indeterminate: Updater.indeterminate
        }

        Item { Layout.fillHeight: true }
    }

    Connections {
        target: Updater
        function onStarted() { updateDialog.open(); }
    }
}
```

- [ ] **Step 7: Wire the UI**

`src/qml/main.qml`: replace the `ConsoleDialog { ... }` instance block
with an `UpdateDialog` instance centered the same way, and change the
menu action to
`Action { text: qsTr("Update plugins"); onTriggered: Updater.start() }`.
`src/qml/Explorer.qml`: change
`onLinkActivated: Utils.updateParser()` to
`onLinkActivated: Updater.start()`.

- [ ] **Step 8: Build**

Run the global build command.
Expected: `updater.cpp` compiles, QML module regenerates, link succeeds.

- [ ] **Step 9: Manual end-to-end [manual]**

1. Remove the stored versions to force downloads:
   PowerShell `Remove-Item "$env:LOCALAPPDATA\MoonPlayer\version-*.txt" -ErrorAction SilentlyContinue`.
2. Launch `build/src/moonplayer.exe`, menu → "Update plugins".
3. Observe: dialog opens, status cycles through all three components,
   the bar shows checking animation, determinate download percentage,
   and installing animation, then ends at 100 with the restart note.
4. Verify `%LOCALAPPDATA%\MoonPlayer` contains `lux.exe`,
   `yt-dlp.exe`, `plugins\*.js` and the three `version-*.txt` files.
5. Run "Update plugins" again: expect `All components are up to date.`
6. Error path: disconnect the network, run again, and expect a red
   error line plus a usable close button; existing tools remain intact.

- [ ] **Step 10: Commit**

```bash
git add src/updater.h src/updater.cpp src/qml/UpdateDialog.qml src/qml/main.qml src/qml/Explorer.qml src/CMakeLists.txt
git commit -m "Add native plugin updater with progress dialog"
```

---

### Task 3: Remove the script-based updater and console dialog

**Files:**
- Delete: `src/scripts/update-parsers.sh`
- Delete: `src/scripts/update-parsers.ps1`
- Delete: `src/qml/ConsoleDialog.qml`
- Delete: `src/resources_qt6.qrc`
- Modify: `src/utils.h`, `src/utils.cpp`
- Modify: `src/dialogs.h`, `src/dialogs.cpp`
- Modify: `src/qml/main.qml`
- Modify: `src/CMakeLists.txt`
- Modify: `scripts/deploy-windows.sh`

**Interfaces:**
- Consumes: nothing new.
- Produces: `Dialogs` without any console/process API; `Utils` without
  `updateParser()`.

- [ ] **Step 1: Remove `Utils::updateParser()`**

Delete the declaration from `src/utils.h` and the whole method from
`src/utils.cpp`; drop includes that become unused (`QCoreApplication`,
`QFile`, `dialogs.h`). Keep `environmentVariable` and the path helpers.

- [ ] **Step 2: Remove the console dialog from `Dialogs`**

`src/dialogs.h`: delete the `Q_PROPERTY(consoleOutputs)`, the
`consoleDialog()` method, the `consoleStarted/consoleFinished/
consoleOutputsChanged` signals, `m_process`, `m_consoleOutputs`, and the
`<QProcess>` include. `src/dialogs.cpp`: delete the process setup in the
constructor and the `consoleDialog()` body; keep the `QTimer` include and
the other dialogs.

- [ ] **Step 3: Delete obsolete files**

```bash
git rm src/scripts/update-parsers.sh src/scripts/update-parsers.ps1 \
       src/qml/ConsoleDialog.qml src/resources_qt6.qrc
```

- [ ] **Step 4: `src/CMakeLists.txt` cleanup**

Remove `qml/ConsoleDialog.qml` from `QML_FILES`, remove
`resources_qt6.qrc` from the `qt_add_executable()` argument list, and
delete the now-unused `resources_qt6.qrc` reference if any remains.

- [ ] **Step 5: Packaging script cleanup**

In `scripts/deploy-windows.sh`, delete the line
`cp src/scripts/update-parsers.ps1 "$BUNDLE/"`.

- [ ] **Step 6: Check for leftovers**

Run:
`grep -rn "ConsoleDialog\|updateParser\|update-parsers\|consoleStarted\|consoleOutputs" src scripts CMakeLists.txt`
Expected: no matches.

- [ ] **Step 7: Build**

Run the global build command.
Expected: succeeds with the removed sources.

- [ ] **Step 8: Smoke check [manual]**

Launch the app; menu → "Update plugins" still opens the progress dialog
and completes a run (up-to-date message is fine).

- [ ] **Step 9: Commit**

```bash
git add -A src scripts
git commit -m "Remove script-based updater and console dialog"
```

---

### Task 4: Translations and final verification

**Files:**
- Modify: `src/l10n/zh_CN.ts`

**Interfaces:**
- Consumes: the new `tr()`/`qsTr()` strings from Task 2.
- Produces: Chinese translations for the new updater UI.

- [ ] **Step 1: Build to run lupdate**

Run the global build command. Expected: `src/l10n/zh_CN.ts` gains an
`Updater` context and an `UpdateDialog` context; obsolete `Utils`
console entries disappear.

- [ ] **Step 2: Fill the translations**

In `src/l10n/zh_CN.ts`, add translations (keep `type="unfinished"` as
the rest of the file does):

| Source | Translation |
|---|---|
| Checking %1 for updates… | 正在检查 %1 更新… |
| %1 is up to date. | %1 已是最新版本。 |
| Downloading %1… %2% | 正在下载 %1… %2% |
| Installing %1… | 正在安装 %1… |
| Finished. You need to restart MoonPlayer to load the new plugins. | 更新完成。需要重启 MoonPlayer 才能加载新插件。 |
| All components are up to date. | 所有组件均为最新版本。 |
| Cannot get the latest version of %1. | 无法获取 %1 的最新版本。 |
| No download available for this platform. | 当前平台没有可用的下载。 |
| Network error: %1 | 网络错误：%1 |
| Failed to install %1: %2 | 安装 %1 失败：%2 |
| Update plugins (UpdateDialog context) | 更新插件 |

- [ ] **Step 3: Rebuild**

Run the global build command. Expected: translation compiles into the qm.

- [ ] **Step 4: Verify UTF-16LE compatibility [manual]**

```powershell
$tag = (Invoke-RestMethod https://api.github.com/repos/coslyk/moonplayer-plugins/releases/latest).tag_name
$tag | Out-File -Encoding Unicode "$env:LOCALAPPDATA\MoonPlayer\version-plugins.txt"
```
Run "Update plugins": plugins must be reported up to date (no plugin
download), proving the UTF-16LE BOM is decoded. The file is only
rewritten as UTF-8 the next time plugins actually update.

- [ ] **Step 5: Final acceptance [manual]**

- Chinese UI shows the translated status strings.
- A forced update completes with the restart note; restarting the app
  lists the downloaded plugins in Explorer.
- An up-to-date run shows `All components are up to date.`
- The error path shows the red message and enables close.
- `scripts/deploy-windows.sh` no longer ships any updater script.

- [ ] **Step 6: Commit**

```bash
git add src/l10n/zh_CN.ts
git commit -m "Translate native updater strings"
```

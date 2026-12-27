# yt-dlp Playlist JSON Support — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let MoonPlayer parse yt-dlp playlist JSON: show an episode picker, then play/download the chosen episode through the existing stream-selection flow.

**Architecture:** `ParserYtdlp::parseOutput` keeps parsing yt-dlp's single JSON object and dispatches either to `parsePlaylist` (root has `entries` / `_type == "playlist"`) or to `parseVideo` (single video root or chosen playlist entry). `parsePlaylist` flattens leaf entries, shows a single-select dialog when there is more than one, and hands the chosen entry to `parseVideo`, which owns the existing format extraction, stream selection, and `finishParsing()`. Audio ranking is changed to a bitrate-based score (`asr` → `abr` → `tbr`) and the mp4 DASH pairing bug is fixed so individual entries and single videos actually yield streams.

**Tech Stack:** C++14, Qt 6 (Core/Network/Quick embedded in the app), CMake + Ninja (MSYS2 UCRT64 on Windows).

**Spec:** `docs/superpowers/specs/2026-12-27-ytdlp-playlist-design.md`

## Global Constraints

- C++14 (`CMAKE_CXX_STANDARD 14`); Qt 6.
- `QT_NO_CAST_FROM_ASCII` is defined project-wide: wrap every C++ string literal in `QStringLiteral(...)`.
- The working tree already contains uncommitted user changes (error details in `ParserBase::showErrorDialog`, `MessageDialog.qml` size, `parserYtdlp.cpp` using `-J --no-update --no-playlist` and `simplified()` on Windows). Keep them; `runParser` arguments do not change.
- No test framework exists in this repo and none may be added. Verification is the Windows build plus the manual runtime checks marked **[manual]**.
- Build command (Git Bash, repo root; `build/` already exists with Ninja + Debug; do not build while MoonPlayer is running):
  `PATH="/c/msys64/ucrt64/bin:$PATH" C:/msys64/ucrt64/bin/cmake.exe --build build`
  Expected: exit 0 and `Linking CXX executable src\moonplayer.exe`.
- Launch command for manual checks: `QT_FORCE_STDERR_LOGGING=1 PATH="/c/msys64/ucrt64/bin:$PATH" build/src/moonplayer.exe`
- yt-dlp is invoked from `~/AppData/Local/MoonPlayer/yt-dlp` (resolves to `yt-dlp.exe`); the sample playlist JSON is `C:/Users/yikun/Develop/yt-dlp-output.json`.
- The build runs lupdate on `src/l10n/zh_CN.ts`; fill new entries there after the first build, then rebuild to regenerate the `.qm`.
- Do not commit unless the user asks.

## Review Focus

Failure modes most likely to bite a user, each pinned to the task that owns the code:

1. Bilibili-style DASH entry whose audio formats have no `asr` (only `abr`/`tbr`) → best m4a audio is still selected and paired with mp4 DASH video, instead of yielding zero streams (Task 1 steps 2–4).
2. mp4 video with only WebM audio present (or webm video with only m4a audio) → the video is skipped, never paired with another container's audio and never dereferencing an empty `urls` list (Task 1 step 2).
3. Playlist `entries` containing null/unavailable entries or nested playlist entries → skipped/flattened, and the picked index maps to the entry shown in the dialog (Task 2 steps 2, 6).
4. Cancel in the episode dialog → nothing is parsed, played, or downloaded and the app does not crash (Task 2 step 2, manual step 6).
5. Single-entry playlist skips the episode dialog; a video URL that also belongs to a playlist still parses as one video because `--no-playlist` stays (Task 2 step 2, manual step 6).

---

### Task 1: Extract `parseVideo`, fix audio score and DASH audio pairing

**Files:**
- Modify: `src/parserYtdlp.h`
- Modify: `src/parserYtdlp.cpp:79-172`

**Interfaces:**
- Consumes: existing `convertToStream`, `Stream`, `result`, `finishParsing()`.
- Produces (Task 2 relies on):
  - `void ParserYtdlp::parseVideo(const QJsonObject &item, const QString &playlistTitle)` — private; parses one video JSON object (single-video root or playlist entry). `result.title` is `item["title"]`; if `playlistTitle` is non-empty and differs from the entry title, the title becomes `playlistTitle + " - " + entryTitle` (or just `playlistTitle` when the entry title is empty). Fills `result` and calls `finishParsing()`.

- [ ] **Step 1: Declare `parseVideo` in `src/parserYtdlp.h`**

In the `private:` section next to `convertToStream`, add:

```cpp
    void parseVideo(const QJsonObject &item, const QString &playlistTitle);
```

Also add `#include <QJsonObject>` (and `#include <QJsonArray>` for Task 2) to the header if the build complains about incomplete types; the header currently relies on transitive includes.

- [ ] **Step 2: Modify `src/parserYtdlp.cpp`**

Add a file-local score helper above `parseOutput`:

```cpp
static double audioScore(const QJsonObject &item)
{
    const double asr = item[QStringLiteral("asr")].toDouble();
    if (asr > 0)
        return asr;
    const double abr = item[QStringLiteral("abr")].toDouble();
    if (abr > 0)
        return abr;
    return item[QStringLiteral("tbr")].toDouble();
}
```

Split `parseOutput`: keep reading stdout, JSON parsing, and validation; replace the `!root.contains("formats")` check and the body after it with a dispatch:

```cpp
    QJsonParseError json_error;
    QJsonObject root = QJsonDocument::fromJson(output, &json_error).object();
    if (json_error.error != QJsonParseError::NoError || !root.contains(QStringLiteral("formats")))
    {
        showErrorDialog(QString::fromUtf8(m_process.readAllStandardError()));
        return;
    }
    parseVideo(root, QString());
```

Move the previous body (from `result.title = ...` through `finishParsing()`) into `void ParserYtdlp::parseVideo(const QJsonObject &item, const QString &playlistTitle)` with these changes:

- Title:

```cpp
    QString title = item[QStringLiteral("title")].toString();
    if (!playlistTitle.isEmpty() && playlistTitle != title)
    {
        title = title.isEmpty() ? playlistTitle : playlistTitle + QStringLiteral(" - ") + title;
    }
    result.title = title;
```

- Form scope: use `item[QStringLiteral("formats")].toArray()` instead of `root[...]`.
- Audio selection: replace `int bestMp4AudioAsr = 0; int bestWebmAudioAsr = 0;` with

```cpp
    double bestMp4AudioScore = -1;
    double bestWebmAudioScore = -1;
```

  and in the `vcodec == "none"` branch replace the `asr` comparison with

```cpp
            const QString ext = item[QStringLiteral("ext")].toString();
            const double score = audioScore(item);
            if (ext == QStringLiteral("webm") && score > bestWebmAudioScore)
            {
                convertToStream(item, bestWebmAudio);
                bestWebmAudioScore = score;
            }
            else if (ext == QStringLiteral("m4a") && score > bestMp4AudioScore)
            {
                convertToStream(item, bestMp4Audio);
                bestMp4AudioScore = score;
            }
```

- DASH pairing: use `bestWebmAudioScore >= 0` for `webm` containers and `bestMp4AudioScore >= 0` for `mp4` containers (the mp4 branch currently checks the WebM score — that is the bug being fixed).
- Audio-only options: emit when `bestWebmAudioScore >= 0` / `bestMp4AudioScore >= 0` respectively.

- [ ] **Step 3: Build**

Run the build command from Global Constraints. Expected: exit 0.

- [ ] **Step 4: [manual] Verify single-video parsing — Review Focus 1 & 2**

With MoonPlayer running (see launch command), open URL `https://www.bilibili.com/bangumi/play/ep247861` (or any Bilibili DASH video URL; cookies may be needed if the site requires login).

Expected: the stream selection dialog appears with 6 video formats (360P/480P mp4 variants) plus "Audio only (m4a)". Before this task the same URL failed with "The video has no streams…". Choosing any 480P format plays video with audio.

Offline fallback if the site is unreachable: back up `~/AppData/Local/MoonPlayer/yt-dlp.exe`, temporarily replace it with a stub executable that prints a single-entry JSON built from `yt-dlp-output.json` (one object of the `entries` array, e.g. saved under `build/single.json`) to stdout, rerun the check, then restore the original `yt-dlp.exe`.

---

### Task 2: Parse playlist JSON and show the episode picker

**Files:**
- Modify: `src/parserYtdlp.h`
- Modify: `src/parserYtdlp.cpp` (`parseOutput`, new `parsePlaylist`, `collectEntries`)
- Modify: `src/l10n/zh_CN.ts`

**Interfaces:**
- Consumes: `parseVideo(const QJsonObject &, const QString &)` (Task 1); `Dialogs::selectionDialog(const QString &title, const QStringList &items, std::function<void(int, bool)> callback, const QString &checkboxText)` (existing; callback not invoked on Cancel, checkbox hidden when `checkboxText` is empty).
- Produces: nothing used by later tasks.

- [ ] **Step 1: Declare playlist helpers in `src/parserYtdlp.h`**

Add to the `private:` section (with `#include <QJsonArray>` in the header):

```cpp
    void collectEntries(const QJsonArray &entries, QJsonArray &videos) const;
    void parsePlaylist(const QJsonObject &root);
```

- [ ] **Step 2: Implement playlist parsing in `src/parserYtdlp.cpp`**

`collectEntries`: for each element of `entries`: skip non-objects; if the object has a non-empty `formats` array, append it to `videos`; otherwise recurse into its `entries` array.

`parsePlaylist(const QJsonObject &root)`:

- Collect `root["entries"].toArray()` via `collectEntries`.
- If empty: `showErrorDialog(tr("The playlist has no playable videos.")); return;`
- `const QString playlistTitle = root[QStringLiteral("title")].toString();`
- If exactly one entry: `parseVideo(videos.at(0).toObject(), playlistTitle); return;`
- Otherwise build `QStringList titles` from each entry's `title` (fallback to `id` when empty), then call:

```cpp
    Q_ASSERT(Dialogs::instance() != nullptr);
    Dialogs::instance()->selectionDialog(playlistTitle, titles, [this, videos, playlistTitle](int index, bool) {
        if (index >= 0 && index < static_cast<int>(videos.size()))
            parseVideo(videos.at(index).toObject(), playlistTitle);
    }, QString());
```

Update the `parseOutput` dispatch after the JSON parse error check:

```cpp
    if (json_error.error != QJsonParseError::NoError)
    {
        showErrorDialog(QString::fromUtf8(m_process.readAllStandardError()));
        return;
    }
    if (root.contains(QStringLiteral("entries")) || root[QStringLiteral("_type")].toString() == QStringLiteral("playlist"))
    {
        parsePlaylist(root);
    }
    else if (root.contains(QStringLiteral("formats")))
    {
        parseVideo(root, QString());
    }
    else
    {
        showErrorDialog(QString::fromUtf8(m_process.readAllStandardError()));
    }
```

- [ ] **Step 3: Build (runs lupdate, adds the new string to `zh_CN.ts`)**

Run the build command from Global Constraints. Expected: exit 0; `src/l10n/zh_CN.ts` gains a `ParserYtdlp` entry for `The playlist has no playable videos.` with `type="unfinished"`.

- [ ] **Step 4: Fill the Chinese translation in `src/l10n/zh_CN.ts`**

Set the translation body for `The playlist has no playable videos.` to `播放列表中没有可播放的视频。` (keep `type="unfinished"`, matching neighboring entries).

- [ ] **Step 5: Rebuild (regenerates the `.qm`)**

Run the build command again. Expected: exit 0. If `src/l10n/zh_CN.qm`'s modification time did not change, delete it and rebuild once.

- [ ] **Step 6: [manual] Runtime checks — Review Focus 3, 4, 5**

Using either the real playlist URL `https://www.bilibili.com/bangumi/play/ss846` or the offline stub printing `C:/Users/yikun/Develop/yt-dlp-output.json` (same backup/restore procedure as Task 1):

1. Open the playlist URL. Expected: a selection dialog titled `电波女与青春男` lists entries `1` … `13`, with no checkbox; no stream dialog appears yet.
2. Pick entry `2` and confirm. Expected: the stream selection dialog appears (6 video formats + "Audio only (m4a)"); the item added to the playlist / downloader is titled `电波女与青春男 - 2`.
3. Reopen, choose an episode, then press Cancel in the episode dialog. Expected: nothing new is added to the playlist or downloader and no error dialog appears.
4. Open a single-video URL (`https://www.bilibili.com/bangumi/play/ep247861`) whose URL may carry playlist parameters. Expected: it parses as one video with the stream selection dialog directly (`--no-playlist` still in effect).
5. If a playlist with one entry is available (or via a stub printing a single-entry playlist `{"_type":"playlist","title":"T","entries":[<one entry>]}`): expected: no episode dialog, straight to stream selection, title `T - <entry title>` (or `T` if titles match).
6. If a stub returns `{"_type":"playlist","title":"x","entries":[]}`: expected: error dialog with `播放列表中没有可播放的视频。` (English source text in non-Chinese locale).

# yt-dlp Playlist JSON Support — Design

Date: 2026-12-27
Status: Proposed

## Intent

MoonPlayer currently parses only yt-dlp's single-video JSON. When the URL
is a playlist, yt-dlp returns playlist JSON (`_type: "playlist"`,
`entries: [...]`, each entry with its own `formats`; format reference:
`yt-dlp-output.json`) and parsing fails. Add support so the user can pick
an episode from the playlist and then play or download it through the
existing stream-selection flow.

Decisions made with the user:

- Approach "pick an episode first" was chosen over importing every entry
  into MoonPlayer's playlist, or importing entries with yt-dlp's default
  format selection.
- `--no-playlist` is kept in the yt-dlp invocation: playlist-only URLs
  still return playlist JSON, while video URLs that also belong to a
  playlist keep parsing as a single video.

## Findings / Constraints

- `ParserYtdlp::parseOutput` requires top-level `formats` and treats the
  root object as one video. `ParserBase::Result` describes one video
  (title, stream_types, streams); `finishParsing` shows the stream
  selection dialog and `finishStreamSelection` adds either one playlist
  item or one download task.
- Sample `yt-dlp-output.json`: 13 entries, each with 9 formats — 6
  video-only mp4 (DASH, `acodec: "none"`) and 3 audio-only m4a
  (`vcodec: "none"`, `abr` 67/132/193, no `asr` field). There are no
  combined audio+video formats.
- Existing audio selection ranks by `asr`, which is absent in Bilibili
  formats, so no audio track is chosen. The mp4 video + DASH audio branch
  checks the WebM audio score instead of the mp4 score. As a result the
  sample yields zero streams even as a single video; this must be fixed
  for playlist entries (and single videos) to play.
- `Dialogs::selectionDialog` is single-select; Cancel does not invoke the
  callback; the checkbox is hidden when `checkboxText` is empty.
- `QJsonArray` playlist entries may be null/unavailable or nested
  playlists (`entries` inside an entry).

## Behavior

- A JSON root is a playlist when it has an `entries` array and no
  top-level `formats` (or `_type == "playlist"`).
- Valid entries are leaf video entries (objects with a non-empty
  `formats` array), collected recursively from nested `entries`; null or
  format-less entries are skipped.
- More than one valid entry: show the existing selection dialog, dialog
  title = playlist `title`, items = entry `title`s, no checkbox
  (`checkboxText` empty). Accepting parses the chosen entry with the
  existing single-video logic (stream selection dialog, per-host
  remembered profile, play or download). Cancel does nothing.
- Exactly one valid entry: skip the episode dialog and parse it directly.
- No valid entries: show the error dialog (empty playlist).
- Resulting title: if the playlist has a non-empty title different from
  the entry title, `"<playlist title> - <entry title>"`; otherwise the
  entry title. (Existing illegal-character replacement in
  `finishParsing` still applies.)
- Download mode works the same way, one chosen episode per parse.
- Audio selection score: `asr` if > 0, otherwise `abr` if > 0, otherwise
  `tbr`; pick the best WebM audio and best M4A audio by score. For DASH
  video, pair with the audio of the matching container (webm video →
  best webm audio, mp4 video → best mp4 audio); skip the video if that
  audio is missing. Audio-only options behave as before.

## Design

- `parserYtdlp.h/.cpp`:
  - `parseOutput`: parse JSON; if playlist → `parsePlaylist(root)`, else
    `parseVideo(root, QString())`.
  - `collectEntries(const QJsonArray& entries, QJsonArray& videos)`:
    recursive flattening of leaf video entries.
  - `parsePlaylist(const QJsonObject& root)`: collect entries; 1 entry →
    parse directly; >1 → `Dialogs::selectionDialog` with a callback that
    calls `parseVideo(entry, playlistTitle)`; 0 → error dialog.
  - `parseVideo(const QJsonObject& item, const QString& playlistTitle)`:
    existing format extraction, stream types/streams, audio selection and
    `finishParsing()`, using `item["title"]` (or prefixed title).
  - Score type changes to double and the mp4 DASH branch condition is
    fixed to check the mp4 audio score.
- `runParser` arguments stay as they are in the working tree
  (`-J`, `--no-update`, `--no-playlist`, `--user-agent`, proxy, cookies).
- `l10n/zh_CN.ts`: add translations for new user-visible strings (empty
  playlist error).
- Existing uncommitted working-tree changes (error details in
  `ParserBase::showErrorDialog`, `MessageDialog` size) are kept.

## Verification

- Build with the existing MSYS2 Ninja build directory.
- With a URL that returns a playlist (or by feeding the sample JSON as
  yt-dlp output): the dialog lists the 13 episode titles ("1"…"13") under
  the playlist title; choosing an episode shows the stream selection
  dialog (6 DASH video formats + "Audio only (m4a)"); playing uses the
  video and best m4a audio.
- Single-video URLs still show stream selection directly.
- Cancel on the episode dialog does nothing; a playlist with no valid
  entries shows an error.

## Left to the Builder

- Exact helper signatures and whether title prefixing happens inside
  `parseVideo` or its callers.
- Exact wording of the empty-playlist error message and its zh_CN
  translation.

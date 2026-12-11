# Prevent Screen Off During Playback — Design

Date: 2026-12-10
Status: Approved

## Intent

While MoonPlayer plays a video, the screen should not turn off and the
system should not sleep. This is exposed as a new option in Settings,
enabled by default. The user asked for it directly; the main use case is
watching long videos without touching input devices.

## Findings / Constraints

- mpv's built-in `--stop-screensaver` option is a no-op under libmpv:
  mpv sends `VOCTRL_KILL_SCREENSAVER` to the VO, and `vo_libmpv.c` does
  not implement it (verified against mpv 0.42 sources and the local
  mpv 0.42.0 install). The frontend must implement inhibition itself.
- Windows builds use MSYS2 (ucrt64) with Qt 6 and system libmpv; the
  existing `build/` directory uses Ninja.
- Linux packages are built via `debian/`; macOS builds were removed from
  CI, though the source still supports the APPLE branch in CMake.

## Approaches Considered

1. Use mpv `--stop-screensaver` — rejected: no-op with libmpv (above).
2. Platform-specific inhibition inside MoonPlayer (chosen) — Windows
   `SetThreadExecutionState`; Linux D-Bus `org.freedesktop.ScreenSaver`
   with an `org.gnome.SessionManager` fallback; macOS IOKit assertion.
3. A Qt-only solution — no cross-platform Qt API exists for screen
   saver inhibition.

## Behavior

- Inhibit while `m_state == VIDEO_PLAYING` (includes buffering; playlist
  continuous playback keeps the state, so inhibition does not flicker).
- Release when paused, stopped, playback ends, or an error returns mpv
  to idle.
- The option is re-read from QSettings on every playback-state change,
  so an edit applies from the next transition (next file, pause/resume,
  stop); edits made during uninterrupted playback do not apply until
  such a transition (QSettings offers no change notification).
- On process exit or crash the OS releases the inhibition automatically
  (thread-bound execution state, D-Bus connection lifetime, IOKit
  assertion lifetime).
- The option is on by default for existing users: no stored key means
  `true` in both QML and C++.

## Design

- **Settings UI**: CheckBox in the "Play" section of `Settings.qml`,
  text `qsTr("Prevent the screen from turning off while playing")`,
  bound via `Qt.labs.settings` alias `stop_screensaver` in category
  `player` (QSettings key `player/stop_screensaver`), `checked: true`
  as the default. The Settings page holds no reference to the player
  object; the checkbox only persists the value.
- **Playback logic** in `MpvObject`: private `updateScreenSaver()`
  reads `player/stop_screensaver` (default `true`) from QSettings and
  calls `ScreenSaver::setInhibited(stopScreensaver && playing)`; it is
  called from `onMpvEvent()` after the state transitions that matter
  (`MPV_EVENT_FILE_LOADED`, `pause` property change, `MPV_EVENT_IDLE`).
  There is no QML→C++ setter and no cached setting value.
- **Platform module**: new `src/platform/screensaver.h` declaring
  `ScreenSaver::setInhibited(bool)` (idempotent), with per-platform
  implementations selected in `src/CMakeLists.txt`:
  - `screensaver_win.cpp`: `SetThreadExecutionState(ES_CONTINUOUS |
    ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED)` while inhibited,
    `ES_CONTINUOUS` alone when released. Called on the GUI thread.
  - `screensaver_linux.cpp`: QtDBus `Inhibit`/`UnInhibit` on
    `org.freedesktop.ScreenSaver`; on failure fall back to
    `org.gnome.SessionManager.Inhibit` with flag 8 (inhibit idle) and
    remember which service/cookie to release.
  - `screensaver_mac.cpp`: `IOPMAssertionCreateWithName` with
    `kIOPMAssertionTypeNoDisplaySleep` / `IOPMAssertionRelease`.
- **CMake**: root `find_package(Qt6 ... DBus)` only for
  `UNIX AND NOT APPLE`; link `Qt6::DBus` on Linux and
  `-framework IOKit` on macOS. Windows needs no extra library.
- **Packaging**: no `debian/control` changes; Qt6DBus comes with
  `qt6-base-dev` at build time and `libqt6dbus6` via
  `${shlibs:Depends}` at runtime.
- **Translation**: lupdate adds the new source string to `zh_CN.ts`
  during the build; fill in `播放视频时阻止屏幕关闭`.

## Decisions Made With the User

- Option default: enabled.
- Pausing releases the inhibition (mpv "yes" semantics); explicitly
  approved — the screen may turn off while paused.
- Revision 2026-12-11 (user feedback): the option must be read inside
  `MpvObject` via QSettings; `Settings.qml` must not receive the player
  object. Consequence: setting edits apply at the next playback-state
  change rather than instantly.

## Verification

- Build with the existing MSYS2 Ninja build directory.
- While playing, `powercfg /requests` should list MoonPlayer under
  DISPLAY and SYSTEM; after pause/stop no requests remain.
- Optional end-to-end check: temporarily set the display timeout to one
  minute and observe.

## Left to the Builder

- Exact D-Bus fallback and error handling; quiet failure is acceptable.
- Whether to log inhibit failures (suggest `qDebug`/`qWarning`).
- No NEWS/docs changes are planned for this feature.

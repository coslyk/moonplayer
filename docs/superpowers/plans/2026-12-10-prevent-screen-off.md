# Prevent Screen Off During Playback — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a MoonPlayer setting (default on) that prevents the screen from turning off while a video is playing.

**Architecture:** A new platform module `ScreenSaver::setInhibited(bool)` — Windows `SetThreadExecutionState`, Linux D-Bus `org.freedesktop.ScreenSaver` with an `org.gnome.SessionManager` fallback, macOS IOKit assertion. `MpvObject` evaluates playback-state transitions against the `player/stop_screensaver` setting and drives the module; the Settings page exposes a checkbox bound to that setting.

**Tech Stack:** C++14, Qt 6 (Core/Qml/Quick/Gui/OpenGL/Network; QtDBus on Linux only), libmpv via the project's `Mpv::Handle` wrapper, CMake + Ninja (MSYS2 UCRT64 on Windows), QML (Qt Quick Controls 2).

**Spec:** `docs/superpowers/specs/2026-12-10-prevent-screen-off-design.md`

## Global Constraints

- C++14 (`CMAKE_CXX_STANDARD 14`); Qt 6.
- `QT_NO_CAST_FROM_ASCII` is defined project-wide: wrap every C++ string literal in `QStringLiteral(...)` (or `QLatin1String`/`QLatin1Char`).
- New source files carry the same GPL header as existing files in `src/platform/` (Copyright 2013-2020 Yikun Liu <cos.lyk@gmail.com>).
- QSettings key is exactly `player/stop_screensaver`; default is `true` in both C++ and QML.
- The only inhibition condition: `m_stopScreensaver && (m_state == VIDEO_PLAYING || m_state == TV_PLAYING)`.
- Only new build dependencies: Qt6::DBus on `UNIX AND NOT APPLE`; `-framework IOKit` on `APPLE`. Windows needs no extra library (kernel32 is implicit).
- All `ScreenSaver::setInhibited` calls happen on the GUI thread (MpvObject lives there; QML calls its slot directly).
- This repo has no test framework and none may be added for this change. Verification is: successful Windows build + the manual runtime checks written in each task. Linux/macOS code is compile-verified only by CI (`ubuntu-22.04` in `.github/workflows/build.yml`).
- Build command (Git Bash, from repo root; the `build/` dir already exists with Ninja + Debug):
  `PATH="/c/msys64/ucrt64/bin:$PATH" C:/msys64/ucrt64/bin/cmake.exe --build build`
  CMake re-runs automatically when CMakeLists files change.
- Do not modify `debian/control` (Qt6DBus ships in `qt6-base-dev`; runtime comes via `${shlibs:Depends}`).
- Steps marked **[manual]** need a human (elevated prompt or GUI interaction). After a build failure, fix and re-run the same command.

## Review Focus

Failure modes most likely to bite a user, each pinned to the task that owns the code:

1. MoonPlayer is force-killed while playing → no stuck inhibitor (Task 2, step 8).
2. Playlist auto-advances to the next file → inhibition stays held, no release between items (Task 2, step 9).
3. A file fails to load (e.g. nonexistent path) → mpv returns to idle → inhibition released (Task 2, step 10).
4. Pause releases the inhibition; resuming re-inhibits (Task 2, step 11).
5. The option toggled while playing takes effect immediately (Task 3, step 7).

---

### Task 1: Platform screensaver module

**Files:**
- Create: `src/platform/screensaver.h`
- Create: `src/platform/screensaver_win.cpp`
- Create: `src/platform/screensaver_linux.cpp`
- Create: `src/platform/screensaver_mac.cpp`
- Modify: `CMakeLists.txt` (add Qt6 DBus component, before `find_package(MPV REQUIRED)`)
- Modify: `src/CMakeLists.txt` (platform source lists, and after the `target_link_libraries` block)

**Interfaces:**
- Consumes: nothing.
- Produces: `void ScreenSaver::setInhibited(bool inhibited)` declared in `src/platform/screensaver.h`, namespace `ScreenSaver`. Idempotent (repeated calls with the same argument do nothing). Must be called from the GUI thread.

- [ ] **Step 1: Create `src/platform/screensaver.h`**

GPL header (copy verbatim from `src/platform/graphics.h`) followed by:

```cpp
#ifndef SCREENSAVER_H
#define SCREENSAVER_H

namespace ScreenSaver {

// Prevent the screen from turning off (and the system from sleeping).
// Only state transitions are applied; repeated calls are no-ops.
// Must be called from the GUI thread.
void setInhibited(bool inhibited);

}

#endif // SCREENSAVER_H
```

- [ ] **Step 2: Create `src/platform/screensaver_win.cpp`**

GPL header followed by:

```cpp
#include "screensaver.h"
#include <windows.h>

static bool s_inhibited = false;

void ScreenSaver::setInhibited(bool inhibited)
{
    if (inhibited == s_inhibited)
        return;
    s_inhibited = inhibited;

    SetThreadExecutionState(inhibited
        ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED
        : ES_CONTINUOUS);
}
```

- [ ] **Step 3: Create `src/platform/screensaver_linux.cpp`**

GPL header followed by:

```cpp
#include "screensaver.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDebug>

// Cookie returned by the inhibitor; 0 means "not inhibited".
static uint s_cookie = 0;
static bool s_useGnome = false;

static uint inhibitFreedesktop(void)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.ScreenSaver"),
        QStringLiteral("/org/freedesktop/ScreenSaver"),
        QStringLiteral("org.freedesktop.ScreenSaver"),
        QStringLiteral("Inhibit"));
    msg << QStringLiteral("MoonPlayer") << QStringLiteral("Playing video");
    QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg);
    return reply.isValid() ? reply.value() : 0;
}

static uint inhibitGnome(void)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.gnome.SessionManager"),
        QStringLiteral("/org/gnome/SessionManager"),
        QStringLiteral("org.gnome.SessionManager"),
        QStringLiteral("Inhibit"));
    // flags: 8 == GTK_APPLICATION_INHIBIT_IDLE (inhibit the session being idle)
    msg << QStringLiteral("MoonPlayer") << 0u
        << QStringLiteral("Playing video") << 8u;
    QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg);
    return reply.isValid() ? reply.value() : 0;
}

void ScreenSaver::setInhibited(bool inhibited)
{
    if (inhibited && s_cookie == 0)
    {
        s_cookie = inhibitFreedesktop();
        s_useGnome = (s_cookie == 0);
        if (s_cookie == 0)
            s_cookie = inhibitGnome();
        if (s_cookie == 0)
            qWarning("Failed to inhibit the screen saver");
    }
    else if (!inhibited && s_cookie != 0)
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            s_useGnome ? QStringLiteral("org.gnome.SessionManager")
                       : QStringLiteral("org.freedesktop.ScreenSaver"),
            s_useGnome ? QStringLiteral("/org/gnome/SessionManager")
                       : QStringLiteral("/org/freedesktop/ScreenSaver"),
            s_useGnome ? QStringLiteral("org.gnome.SessionManager")
                       : QStringLiteral("org.freedesktop.ScreenSaver"),
            QStringLiteral("UnInhibit"));
        msg << s_cookie;
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
        s_cookie = 0;
    }
}
```

- [ ] **Step 4: Create `src/platform/screensaver_mac.cpp`**

GPL header followed by:

```cpp
#include "screensaver.h"
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/pwr_mgt/IOPMLib.h>

static IOPMAssertionID s_assertion = kIOPMNullAssertionID;

void ScreenSaver::setInhibited(bool inhibited)
{
    if (inhibited && s_assertion == kIOPMNullAssertionID)
    {
        IOPMAssertionCreateWithName(kIOPMAssertionTypeNoDisplaySleep,
                                    kIOPMAssertionLevelOn,
                                    CFSTR("MoonPlayer is playing video"),
                                    &s_assertion);
    }
    else if (!inhibited && s_assertion != kIOPMNullAssertionID)
    {
        IOPMAssertionRelease(s_assertion);
        s_assertion = kIOPMNullAssertionID;
    }
}
```

- [ ] **Step 5: Modify root `CMakeLists.txt`**

Directly after the existing `find_package(Qt6 REQUIRED COMPONENTS Gui Qml Quick OpenGL Network LinguistTools)` line, add:

```cmake
if (UNIX AND NOT APPLE)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
endif()
```

- [ ] **Step 6: Modify `src/CMakeLists.txt`**

Add one file to each platform branch:

```cmake
if (APPLE)
    list(APPEND SOURCE_FILES
        platform/graphics_mac.cpp
        platform/screensaver_mac.cpp
        platform/paths_mac.cpp
    )
elseif (UNIX AND NOT APPLE)
    list(APPEND SOURCE_FILES
        platform/graphics_linux.cpp
        platform/screensaver_linux.cpp
        platform/paths_linux.cpp
    )
elseif (WIN32)
    list(APPEND SOURCE_FILES
        platform/graphics_win.cpp
        platform/screensaver_win.cpp
        platform/paths_win.cpp
    )
endif()
```

Directly after the existing `target_link_libraries(${PROJECT_NAME} PRIVATE ...)` block (it ends with `Danmaku2AssCPP)`), add:

```cmake
if (UNIX AND NOT APPLE)
    target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::DBus)
endif()

if (APPLE)
    target_link_libraries(${PROJECT_NAME} PRIVATE "-framework IOKit")
endif()
```

- [ ] **Step 7: Build (Windows)**

Run:
`cd C:/Users/yikun/Develop/moonplayer && PATH="/c/msys64/ucrt64/bin:$PATH" C:/msys64/ucrt64/bin/cmake.exe --build build`

Expected: exit 0, final line `[N/N] Linking CXX executable src\moonplayer.exe`. (Nothing calls the module yet; this proves it compiles and the CMake wiring is correct.)

- [ ] **Step 8: Commit**

```bash
git add CMakeLists.txt src/CMakeLists.txt src/platform/screensaver.h src/platform/screensaver_win.cpp src/platform/screensaver_linux.cpp src/platform/screensaver_mac.cpp
git commit -m "Add platform screen saver inhibition module"
```

---

### Task 2: MpvObject integration

**Files:**
- Modify: `src/mpvObject.h` (add one public slot, one private method, one member)
- Modify: `src/mpvObject.cpp` (include, constructor, two methods, three call sites in `onMpvEvent`)

**Interfaces:**
- Consumes: `ScreenSaver::setInhibited(bool)` from Task 1 (`#include "platform/screensaver.h"`).
- Produces: public slot `void MpvObject::setStopScreensaver(bool enabled)` — QML calls it in Task 3. Reads setting `player/stop_screensaver` (default `true`) in the constructor.

- [ ] **Step 1: Modify `src/mpvObject.h`**

In the `public slots:` section, after `void showText(const QByteArray &text);`, add:

```cpp
    void setStopScreensaver(bool enabled);
```

In the `private:` section, after `void handleMpvError(int code);`, add:

```cpp
    void updateScreenSaver(void);
```

Among the members (next to `bool m_subVisible = true;`), add:

```cpp
    bool m_stopScreensaver = true;
```

- [ ] **Step 2: Modify `src/mpvObject.cpp` — include and constructor**

Add next to `#include "platform/graphics.h"`:

```cpp
#include "platform/screensaver.h"
```

In the constructor, after `QSettings settings;` (line ~122), add:

```cpp
    // Stop the screen saver while a video is playing
    m_stopScreensaver = settings.value(QStringLiteral("player/stop_screensaver"), true).toBool();
```

- [ ] **Step 3: Modify `src/mpvObject.cpp` — add the two methods**

Directly after the existing `void MpvObject::setSubVisible(bool subVisible)` method, add:

```cpp
// Prevent the screen from turning off while a video is playing
void MpvObject::setStopScreensaver(bool enabled)
{
    m_stopScreensaver = enabled;
    updateScreenSaver();
}

void MpvObject::updateScreenSaver(void)
{
    bool playing = (m_state == VIDEO_PLAYING || m_state == TV_PLAYING);
    ScreenSaver::setInhibited(m_stopScreensaver && playing);
}
```

- [ ] **Step 4: Modify `src/mpvObject.cpp` — hook the three state transitions**

In `onMpvEvent()`, case `MPV_EVENT_FILE_LOADED`:

```cpp
        case MPV_EVENT_FILE_LOADED:
            m_state = VIDEO_PLAYING;
            emit stateChanged();
            updateScreenSaver();
            break;
```

In case `MPV_EVENT_PROPERTY_CHANGE`, branch `strcmp(prop->name, "pause") == 0`, after the existing `emit stateChanged();` add:

```cpp
                updateScreenSaver();
```

In case `MPV_EVENT_IDLE`, the `else` branch:

```cpp
            else
            {
                m_state = STOPPED;
                emit stateChanged();
                updateScreenSaver();
            }
```

(Do not add a call in the `playNextItem()` branch — the state intentionally stays `VIDEO_PLAYING` across playlist items.)

- [ ] **Step 5: Build (Windows)**

Run the build command from Global Constraints.

Expected: exit 0, `Linking CXX executable src\moonplayer.exe`.

- [ ] **Step 6: [manual] Runtime check — inhibition while playing (default on)**

1. Create a 60-second test video:
   `PATH="/c/msys64/ucrt64/bin:$PATH" C:/msys64/ucrt64/bin/ffmpeg.exe -f lavfi -i testsrc=duration=60:size=320x240:rate=10 -c:v mpeg4 -y build/test_video.mp4`
2. Launch: `PATH="/c/msys64/ucrt64/bin:$PATH" build/src/moonplayer.exe C:/Users/yikun/Develop/moonplayer/build/test_video.mp4`
   (If playback does not start because the user disabled `player/autoplay`, press `Space` or click the item in the playlist first.)
3. While it plays, in an **elevated** terminal run `powercfg -requests`.
   Expected: a `DISPLAY:` and a `SYSTEM:` entry listing `moonplayer.exe` (spec says by default on; no UI exists yet).
4. Close MoonPlayer, re-run `powercfg -requests`. Expected: no `moonplayer.exe` entries.

If elevation is unavailable, the user can verify with Windows Settings → System → Power: set “Turn off my screen after” to 1 minute and observe that the screen stays on while playing.

- [ ] **Step 7: [manual] Runtime check — non-admin alternative**

If the elevated `powercfg` step cannot be done, run the app playing the test video for >1 minute with a 1-minute display timeout and confirm the screen stays on. Restore the timeout afterwards.

- [ ] **Step 8: [manual] Review Focus 1 — force-kill releases the inhibitor**

While playing (and inhibition confirmed), run `taskkill /IM moonplayer.exe /F`, then check `powercfg -requests` (elevated). Expected: no `moonplayer.exe` DISPLAY/SYSTEM request remains.

- [ ] **Step 9: [manual] Review Focus 2 — playlist auto-advance keeps inhibition**

Launch with two test videos as arguments (generate a second one, or `cp build/test_video.mp4 build/test_video2.mp4`):
`build/src/moonplayer.exe C:/Users/yikun/Develop/moonplayer/build/test_video.mp4 C:/Users/yikun/Develop/moonplayer/build/test_video2.mp4`
Watch across the first file's end. Expected: `powercfg -requests` (elevated) still lists `moonplayer.exe` during and after the transition (no gap where the request disappears).

- [ ] **Step 10: [manual] Review Focus 3 — failed load releases the inhibitor**

Launch with a nonexistent file: `build/src/moonplayer.exe C:/Users/yikun/Develop/moonplayer/build/no_such_file.mp4`. Expected: mpv returns to idle; `powercfg -requests` shows no `moonplayer.exe` request.

- [ ] **Step 11: [manual] Review Focus 4 — pause releases, resume re-inhibits**

While playing (window focused), press `Space` to pause. Expected: the `moonplayer.exe` request disappears from `powercfg -requests` (elevated). Press `Space` again. Expected: the request reappears.

- [ ] **Step 12: Commit**

```bash
git add src/mpvObject.h src/mpvObject.cpp
git commit -m "Prevent the screen from turning off while playing"
```

---

### Task 3: Settings UI and translation

**Files:**
- Modify: `src/qml/Settings.qml` (root property; `playerSettings` alias; CheckBox in the Play section)
- Modify: `src/qml/Sidebar.qml` (pass `mpv` to the Settings page)
- Modify: `src/l10n/zh_CN.ts` (fill the translation for the new string; lupdate adds the entry during the build)

**Interfaces:**
- Consumes: `MpvObject::setStopScreensaver(bool)` (Task 2) via the `MpvObject` type already imported in `Settings.qml`.
- Produces: persisted setting `player/stop_screensaver` written by `Qt.labs.settings`.

- [ ] **Step 1: Modify `src/qml/Settings.qml`**

At the top of the root `Item {`, add:

```qml
    property MpvObject mpvObject: null
```

In the `playerSettings` `QSettings.Settings` block, add the alias after `autoplay`:

```qml
        property alias stop_screensaver: stopScreensaverCheckBox.checked
```

In the “Play” section, directly after the `autoplayCheckBox` block, add:

```qml
            CheckBox {
                id: stopScreensaverCheckBox
                text: qsTr("Prevent the screen from turning off while playing")
                checked: true
                Layout.columnSpan: 2
                onToggled: if (mpvObject) mpvObject.setStopScreensaver(checked)
            }
```

- [ ] **Step 2: Modify `src/qml/Sidebar.qml`**

Replace:

```qml
        // Settings
        Settings {}
```

with:

```qml
        // Settings
        Settings { mpvObject: mpv }
```

- [ ] **Step 3: Build (runs lupdate, adds the new string to `zh_CN.ts`)**

Run the build command from Global Constraints.

Expected: exit 0. `src/l10n/zh_CN.ts` gains an entry under the `Settings` context with:
`<source>Prevent the screen from turning off while playing</source>` and an empty `<translation type="unfinished"></translation>`.

- [ ] **Step 4: Fill the Chinese translation in `src/l10n/zh_CN.ts`**

For that message, set the translation body to `播放视频时阻止屏幕关闭` (keep the generated `type="unfinished"` attribute, matching the style of neighboring entries, e.g. `打开URL：`).

- [ ] **Step 5: Rebuild (regenerates `src/l10n/zh_CN.qm`, which is gitignored, for the runtime)**

Run the build command again. Expected: exit 0. If `src/l10n/zh_CN.qm`'s modification time did not change, delete it and rebuild once.

- [ ] **Step 6: [manual] UI smoke check — default and persistence**

Launch the app (`PATH="/c/msys64/ucrt64/bin:$PATH" build/src/moonplayer.exe`). Open Settings (`Ctrl+,`). Expected: the new checkbox under “Play” is **checked** on a profile that never saved this key. Uncheck it, quit, relaunch. Expected: it stays unchecked.

- [ ] **Step 7: [manual] Review Focus 5 — toggle takes effect during playback**

While a video is playing with inhibition confirmed (`powercfg -requests`, elevated): open Settings and uncheck the box. Expected: the `moonplayer.exe` request disappears immediately. Check it again. Expected: the request reappears immediately.

- [ ] **Step 8: Commit**

Note: `src/l10n/zh_CN.ts` already had location-only churn in the working tree before this task (from an earlier lupdate run); include the whole file.

```bash
git add src/qml/Settings.qml src/qml/Sidebar.qml src/l10n/zh_CN.ts
git commit -m "Add setting to prevent screen from turning off"
```

- [ ] **Step 9: Commit the design and plan documents**

```bash
git add docs/superpowers/specs/2026-12-10-prevent-screen-off-design.md docs/superpowers/plans/2026-12-10-prevent-screen-off.md
git commit -m "Add screen saver feature design and plan"
```

---

## Verification Summary

- Windows: full build after each task, plus manual `powercfg -requests`/screen-timeout checks in Tasks 2–3.
- Linux: CI builds the Debian package on `ubuntu-22.04` after pushing to `develop`; no local runtime.
- macOS: not built by CI; source-only change, standard IOKit API.

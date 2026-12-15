# yt-dlp `--cookies-from-browser` Support — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let MoonPlayer's yt-dlp parser take cookies from a browser chosen in a Settings dropdown.

**Architecture:** `ParserYtdlp::runParser` reads the QSettings key `network/cookies_from_browser` and forwards it as `--cookies-from-browser <browser>`. `Settings.qml` exposes a ComboBox in a new "Cookies" section that stores the chosen browser name (empty string for Disabled) in the same key.

**Tech Stack:** C++14, Qt 6 (Core/Qml/Quick), QML (Qt Quick Controls 2, `Qt.labs.settings`), CMake + Ninja (MSYS2 UCRT64 on Windows).

**Spec:** `docs/superpowers/specs/2026-12-15-cookies-from-browser-design.md`

## Global Constraints

- `QT_NO_CAST_FROM_ASCII` is defined project-wide: wrap every C++ string literal in `QStringLiteral(...)`.
- QSettings key is exactly `network/cookies_from_browser`; value is the yt-dlp browser name (`chrome`, `chromium`, `edge`, `firefox`, `brave`, `opera`, `vivaldi`, `whale`, `safari`) or empty string for disabled.
- Dropdown entries in order: `qsTr("Disabled")`, `"chrome"`, `"chromium"`, `"edge"`, `"firefox"`, `"brave"`, `"opera"`, `"vivaldi"`, `"whale"`, `"safari"`.
- No test framework may be added. Verification is the Windows build plus the manual checks marked **[manual]**.
- Build command (Git Bash, repo root; `build/` already exists with Ninja + Debug; do not build while MoonPlayer is running):
  `PATH="/c/msys64/ucrt64/bin:$PATH" C:/msys64/ucrt64/bin/cmake.exe --build build`
- The build runs lupdate on `src/l10n/zh_CN.ts`; fill new entries there after the first build.

## Review Focus

Failure modes most likely to bite a user, each pinned to the task that owns the code:

1. Setting unset or Disabled → no `--cookies-from-browser` argument; parsing behaves exactly as before (Task 1 step 3, Task 2 step 6).
2. Selected browser unavailable on the platform (e.g. `safari` on Windows) → yt-dlp fails with its error (stderr logged), the existing "Parse failed" dialog appears, no crash (Task 1 step 3).
3. Choice persists across restart and the dropdown reflects the stored browser (Task 2 step 6).
4. Stored value not in the list (manual edit / stale value) → dropdown falls back to Disabled without crashing; leading/trailing whitespace in the stored string is trimmed before use (Task 1 step 3, Task 2 step 6).
5. "Disabled" writes an empty string (not the translated label) so C++ never passes a localized word to yt-dlp (Task 2 step 6).

---

### Task 1: Forward the setting to yt-dlp

**Files:**
- Modify: `src/parserYtdlp.cpp` (`ParserYtdlp::runParser`, around lines 55-70)

**Interfaces:**
- Consumes: QSettings key `network/cookies_from_browser` (string, may be absent).
- Produces: yt-dlp argument pair `--cookies-from-browser <browser>` when the stored value is non-empty.

- [ ] **Step 1: Modify `src/parserYtdlp.cpp`**

In `ParserYtdlp::runParser`, after the existing proxy `else if` block and before `args << url.toString();`, add:

```cpp
    const QString cookiesFromBrowser = settings.value(QStringLiteral("network/cookies_from_browser")).toString().trimmed();
    if (!cookiesFromBrowser.isEmpty())
    {
        args << QStringLiteral("--cookies-from-browser") << cookiesFromBrowser;
    }
```

- [ ] **Step 2: Build (Windows)**

Run the build command from Global Constraints.

Expected: exit 0, final line `Linking CXX executable src\moonplayer.exe`.

- [ ] **Step 3: [manual] Runtime check — flag reaches yt-dlp only when set**

The UI does not exist yet, so write the setting directly to the registry (QSettings native format on Windows):

1. Set the value: `reg add "HKCU\\Software\\coslyk\\MoonPlayer\\network" /v cookies_from_browser /t REG_SZ /d safari /f`
2. Launch from Git Bash with stderr logging enabled:
   `QT_FORCE_STDERR_LOGGING=1 PATH="/c/msys64/ucrt64/bin:$PATH" build/src/moonplayer.exe`
   Open a video URL that normally parses without cookies (e.g. a public YouTube video).
   Expected: parsing fails with the "Parse failed" dialog, and stderr contains yt-dlp's `ERROR: unsupported platform: win32` (proves `--cookies-from-browser safari` was passed). No crash. (If stderr is not visible in your terminal, the failing parse with `safari` versus the successful parse in step 3 is sufficient.)
3. Clear the value: `reg delete "HKCU\\Software\\coslyk\\MoonPlayer\\network" /v cookies_from_browser /f`
   (or set it to an empty string / whitespace: `reg add ... /d "  " /f` to exercise trimming).
   Re-parse the same URL. Expected: parses normally as before (Review Focus 1 & 4).

- [ ] **Step 4: Commit**

```bash
git add src/parserYtdlp.cpp
git commit -m "Pass cookies-from-browser setting to yt-dlp"
```

---

### Task 2: Settings dropdown and translation

**Files:**
- Modify: `src/qml/Settings.qml` (`networkSettings` block; new section after Proxy)
- Modify: `src/l10n/zh_CN.ts` (new messages under the `Settings` context, added by lupdate during the build)

**Interfaces:**
- Consumes: QSettings key `network/cookies_from_browser` (Task 1 reads it).
- Produces: persisted setting `network/cookies_from_browser` written by `Qt.labs.settings`, browser name string or `""`.

- [ ] **Step 1: Modify `src/qml/Settings.qml` — Settings property**

In the `networkSettings` `QSettings.Settings` block, after `property alias proxy_only_for_parsing: proxyParsingOnlyCheckBox.checked`, add:

```qml
        property string cookies_from_browser: ""
```

- [ ] **Step 2: Modify `src/qml/Settings.qml` — Cookies section**

In the `GridLayout`, directly after the `proxyParsingOnlyCheckBox` block and before the `// Downloader` section, add:

```qml
            // Cookies
            SectionLabel { text: qsTr("Cookies"); Layout.topMargin: 20 }

            Label { text: qsTr("Cookies from browser:"); Layout.columnSpan: 2 }
            ComboBox {
                id: cookiesFromBrowserComboBox
                model: [ qsTr("Disabled"), "chrome", "chromium", "edge", "firefox", "brave", "opera", "vivaldi", "whale", "safari" ]
                Layout.columnSpan: 2
                currentIndex: {
                    const index = model.indexOf(networkSettings.cookies_from_browser);
                    return index >= 0 ? index : 0;
                }
                onActivated: networkSettings.cookies_from_browser = currentIndex === 0 ? "" : model[currentIndex]
            }
```

- [ ] **Step 3: Build (runs lupdate, adds new strings to `zh_CN.ts`)**

Run the build command from Global Constraints.

Expected: exit 0. `src/l10n/zh_CN.ts` gains three entries under the `Settings` context with empty `<translation type="unfinished"></translation>`:
`Cookies`, `Cookies from browser:`, `Disabled`.

- [ ] **Step 4: Fill the Chinese translations in `src/l10n/zh_CN.ts`**

Set the translation bodies (keep `type="unfinished"`, matching neighboring entries):
- `Cookies` → `Cookie`
- `Cookies from browser:` → `从浏览器读取 Cookie：`
- `Disabled` → `禁用`

- [ ] **Step 5: Rebuild (regenerates `src/l10n/zh_CN.qm`)**

Run the build command again. Expected: exit 0. If `src/l10n/zh_CN.qm`'s modification time did not change, delete it and rebuild once.

- [ ] **Step 6: [manual] UI check — defaults, persistence, stored value**

1. Launch: `PATH="/c/msys64/ucrt64/bin:$PATH" build/src/moonplayer.exe`, open Settings (`Ctrl+,`).
   Expected: a "Cookies"/"Cookie" section after Proxy with a dropdown showing `禁用` (Disabled) on a profile with no stored key.
2. Select `firefox`, quit, relaunch, reopen Settings.
   Expected: dropdown shows `firefox`; registry value `HKCU\Software\coslyk\MoonPlayer\network\cookies_from_browser` is `firefox`.
3. Select `禁用` (Disabled), quit, relaunch.
   Expected: dropdown shows Disabled; registry value is empty string `""` (not `禁用`) (Review Focus 5).
4. Quit, set the registry value to `unknown-browser` via `reg add ... /d unknown-browser /f`, relaunch and open Settings.
   Expected: dropdown shows Disabled, no crash (Review Focus 4).

- [ ] **Step 7: [manual] End-to-end check**

With the dropdown set to `safari` on Windows, parse a public video URL that normally parses without cookies. Expected: "Parse failed" dialog. Set the dropdown back to Disabled and parse again. Expected: parses normally (Review Focus 1 & 2).

- [ ] **Step 8: Commit**

```bash
git add src/qml/Settings.qml src/l10n/zh_CN.ts
git commit -m "Add cookies-from-browser dropdown to settings"
```

- [ ] **Step 9: Commit the design and plan documents**

```bash
git add docs/superpowers/specs/2026-12-15-cookies-from-browser-design.md docs/superpowers/plans/2026-12-15-cookies-from-browser.md
git commit -m "Add cookies-from-browser feature design and plan"
```

---

## Verification Summary

- Windows: full build after each task, plus the manual registry/UI/end-to-end checks in Tasks 1–2.
- Linux/macOS: source-only change, no platform-specific code; CI builds via `.github/workflows/build.yml`.

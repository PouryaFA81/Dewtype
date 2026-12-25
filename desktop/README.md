# Dewtype Desktop

Desktop has an independent preview version and is not yet a replacement for Android’s full feature set. Get the [desktop 0.1.0 preview](https://github.com/PouryaFA81/Dewtype/releases/tag/desktop-v0.1.0). See the [desktop roadmap](../docs/DESKTOP_ROADMAP.md).

## Build and try

On Linux you need CMake, a C++20 compiler, Rust, Python 3, zlib, and Qt 6 Core/GUI/Quick/Quick Controls/Multimedia/Network/DBus development files. On Hyprland install LayerShellQt for the non-focus-stealing edge panel and wl-clipboard for explicit Copy. A normal window remains available.

```sh
cmake -S desktop -B /tmp/dewtype-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/dewtype-build --parallel 3
/tmp/dewtype-build/dewtype
```

Pick a language and press **Download** to fetch its pinned offline model. Desktop uses the same pack catalog as Android for fixed-language recognition. Core transcription has no network requirement after that. Hold the main button to speak, then release; **Start / Finish** is a toggle alternative. The mic closes on release, cancel, failure, or the 60-second preview limit. **Copy text** copies on demand. On Hyprland, shortcut dictation pastes into the original focused window when it is still focused and \`wl-copy\` and \`wtype\` are installed. If the window changed, is a recognized terminal, or the helpers are unavailable, use the transcript’s Copy button; when the clipboard helper is available, the hotkey leaves the text on the clipboard. Auto-paste can be turned off in Dictation settings. For a normal standard window, add `--windowed`; use `--edge left`, `--still`, or `--solid` to tune the panel. The dark workspace and opaque dark panel use a true-black base.

On supported Wayland desktops, the edge panel starts as a small tab. Hover to expand the narrow notch into the edge island. Click the tab or the pin to keep it open or minimize it. The four-direction handle moves the island while held on Hyprland; drag across the screen to the other edge or right-click the handle to switch sides. The sliders icon opens Dictation in the unified workspace. Reopening Dewtype from Apps (or running it again) opens the workspace instead of pinning the island. The island is rendered at the current output scale with native vectors; \`--still\` opts out of the morph. [Cult UI’s Dynamic Island](https://www.cult-ui.com/docs/components/dynamic-island) is a useful motion reference for the expand-in-place interaction; no React code or web dependency is used in this desktop app. The tab shows listening or processing activity without covering the screen.

Choose **Auto-detect** for English/Persian dictation without switching the keyboard layout. It uses both verified offline packs (English and Persian), loading them sequentially if it needs to retry English. It picks a language per dictation, not per word. For other supported languages or for a locked language, select it directly or use a saved profile. The file workspace still uses its explicit language choice.

**Shortcut** requests a system-wide hold shortcut via the Wayland GlobalShortcuts portal when compositor commands are off. On Hyprland, if it says the shortcut was registered but gives no trigger, locate the reported action with `hyprctl globalshortcuts` and bind that exact action via the compositor's `global` dispatcher. Alternatively, running with `--compositor-commands` enables same-user `dewtype --command press|release|toggle|cancel` hooks for an explicit desktop binding. The same-user socket always supports bringing the existing workspace forward; recording commands are available only with the compositor flag. The on-panel controls work without either option. On Omarchy (Hyprland Lua), the following user-level bindings were tested with US and Persian keyboard layouts. Remove conflicting dictation binds first and run Dewtype with the compositor flag at login:

```lua
local dewtype = '"/absolute/path/to/bin/dewtype" --command '
hl.unbind("SUPER + SPACE")
o.bind("Super_L + SPACE", "Omarchy menu", { menu = "root" })
o.bind_hold("code:134", "Dewtype: hold Right Super", dewtype .. "press",
    "Dewtype: release Right Super", dewtype .. "release",
    { ignore_mods = true, long_press = true, non_consuming = true })
o.bind("Super_R + SPACE", "Dewtype: start / stop dictation", dewtype .. "toggle")
```

The preview was tested with synthetic English, Persian, and silence. Keyboard shortcuts were tested on Hyprland; auto-paste and its focus-change fallback were tested in disposable text fields in an isolated Wayland session. Try natural speech on your own microphone before relying on recognition for important text.

## QA

The release-style build does not have fixture injection switches. Compile the dev build with `-DDEWTYPE_FIXTURE_MODE=ON` only for development. For the same model packs and synthetic clips used in these tests, follow [the fixture guide](qa/README.md).

- Verify the real panel and offline backend on the machine, supplying the prepared model folder and synthetic PCM: `QT_QPA_PLATFORM=wayland dewtype --models "$fixtures" --fixture "$fixtures/en.s16le" --verify-fixture panel.png`. It tests cancel/restart and creates a window-only screenshot once the expected words appear.
- To test real press/release event routing without changing host shortcuts, run [mock-shortcuts.py](qa/mock-shortcuts.py) inside an isolated `dbus-run-session` (Python dbus and GLib installed). Use the same fixture invocation with `DEWTYPE_QA_PRIVATE_BUS=1` and `--verify-portal`. The mock rejects unrelated identifiers and sends one repeated press during the held interval. This does not grant OS permissions or verify a user's physical key.
- `dewtype --models TEMP_DIRECTORY --verify-download` verifies downloading the pinned English, Persian and VAD assets to a fresh temporary directory without a mic. Add `--qa-download-language fr` to verify a specific additional route.
- The real Qt audio path was exercised using a temporary PipeWire/Pulse null sink and remapped test source. Only a QA source with the `dewtype_qa_` prefix can be selected by the test switch. Do not use the physical mic for unattended tests.
- Verify explicit copy in an isolated Wayland compositor with a fresh runtime directory; never read the main session's clipboard as test evidence. See the guarded `--verify-copy` QA option.

## Media workspace

Open **File transcription** in the workspace, choose local audio/video (or drop it into the window), and edit the timestamped text. The compact workspace is a small floating window; use its expand/compact icon to switch to a regular window and back without replacing the current job or draft. **Dictation** is a separate page, not a modal dialog. Advanced settings remain in the sliders menu. On Hyprland 0.55+, optionally load `integrations/hyprland.lua` after your desktop defaults to enforce floating, compact geometry and remove duplicate compositor decorations. Other desktops use their normal window-management behavior. Export TXT, Markdown, or DOCX. For a resumable draft, opt into **Keep draft locally**; only timestamps, the editable text and the identity of the selected source are saved in the app's data directory. Source files remain untouched. Drafts are not uploaded. Raw audio decoded for a job stays in bounded memory. The workspace requires a trusted local FFmpeg install.

The QA build can run `--qa-media FILE --qa-media-output TEMP_DIRECTORY` with synthetic source only. Add `--qa-media-language fa` for Persian (or another catalog code and `--qa-expected-word WORD` for its synthetic clip), `--qa-media-no-audio` for a video with no audio track, or `--qa-media-multi` for a long fixture. To exercise stop and resume, run `--qa-media-interrupt` first then `--qa-media-resume` with the same synthetic media and temporary output directory; it verifies the saved position on both sides of a process restart.


The transcript settings gear lets you turn off repeat and stray-script filtering for mixed-language text. It applies to new recognition only; it never edits an existing transcript. The Android and desktop guard tests use a common set of synthetic cases. Run the desktop checks with `ctest --test-dir /tmp/dewtype-build --output-on-failure`.

Add, edit or remove local dictation snippets from the transcript settings gear. They expand whole spoken phrases after recognition, never modify file transcripts, and do not leave the device.

The settings menu also contains named offline language profiles. Selecting a profile switches the recognition language without downloading a model or starting recording. Your last language selection is remembered locally.

Dewtype is offline by default. **Settings → Optional own server** can temporarily send new dictation audio and optional dictionary terms to your own OpenAI-compatible speech endpoint. This is per session, keeps the secret out of saved settings, and never sends file imports. It keeps local recognition available as fallback if the server fails. Public endpoints require HTTPS; tokens require HTTPS or loopback. A second unchecked-by-default option can send recognized text (not saved snippets) to a cleanup model on the same server. If cleanup fails, the original recognized text remains available.

Own-server QA is localhost-only and uses a synthetic clip with `desktop/qa/mock-stt.py`.

**Local dictation history** is off by default. Enable it from settings to keep up to 200 final dictations on this device. Turning the switch off stops future saves; use Remove or Clear all history to delete earlier entries.

## Desktop updates

In **Transcripts → Settings → Check for updates**, Dewtype requests the public desktop version from its GitHub Pages site. It does not check in the background, send recordings or app settings, download binaries, or install updates. If a newer desktop version exists, open its release page to choose your platform. Android releases use a separate version.

### Position the edge island

Hover over the Dewtype edge tab to reveal the grip (three dots) above the dictation control. On Hyprland and Windows, the expanded island follows the grip while you drag. Release to save its position. Other Wayland compositors may place the island on release only. Right-click the grip to move it to the opposite edge. The island remembers its side and relative height across restarts and scales its position to the current display. This does not change the dictation shortcut or the phone-mirroring overlay. Use `--edge left` or `--edge right` for a one-session starting-side override.

# Dewtype Desktop roadmap

Dewtype remains one GPL-3.0-or-later project. Android stays at the repository root; native desktop work lives under `desktop/`, and stable downloads for each platform share `website/`. This is the owner-approved desktop scope; existing Android source remains Kotlin. Desktop code may use a small native UI and the existing vendored Rust engine. No changes to Android dictation behavior are implied by starting the desktop port.

## Rules of work

- Work in `~/Projects/Dewtype-desktop` on `work/dewtype-desktop`, not the existing Android checkout. Use reviewable commits against the current main baseline. Do not force-push.
- One gate at a time: implement → test from the user's entry point → log actual evidence → proceed only after a pass. Distinguish unit, integration, visual and real-device tests. Do not equate screenshots with a working hotkey or a successful build with a release.
- Synthetic/licensed fixture recordings and test editors only. No ambient-mic capture without a deliberate test action. Do not read unrelated personal apps, media, clipboard contents, or Windows files. No internet for the Windows guest; transfer only scoped QA files through the existing share. Homelab builds as `nagibuild` if useful; never write to `/srv/western`.
- Offline by default; no telemetry. Explicit microphone/session start; visible capture status and stop/cancel at all times. Permissions must be narrow, revocable and supported by the OS. No always-on keylogger, automatic capture, click interception, or forced focus changes. For unsupported text insertion, show copy/paste fallback rather than requesting broader privileges.
- Keep local caches, recordings, screenshots, binaries, secrets and user-specific paths out of git. Track model, media backend and toolkit licenses in THIRD_PARTY/NOTICE before shipping. Avoid using project artwork or settings from the visual reference itself.

## Stage 1 · Prove the engine on desktop

Use the same pinned TinyASR ABI, model and VAD as Android. Verify compressed-size and SHA-256 before bounded decompression; reject corrupt files and unsupported languages cleanly. Establish offline decode on x86-64, using a short fixture, known expected words, English plus Persian, monotonic timestamps and rejected silence. Record CPU latency and peak RSS with exact hardware, fixture and build; do not extrapolate from disk size. On the same clips compare to the configured Handy model if feasible without changing Handy's settings. Add a repeatable direct engine check, independent of the Android SDK/JVM and desktop UI.

## Stage 2 · Omarchy dictation

Lightweight tray/application entry and an optional left/right no-focus Wayland edge panel: compact pill controls, dark ink and warm paper, tinted glass and a crisp rim, opaque fallback, keyboard labels, high contrast and reduced motion. Reuse platform-supported compositor shortcuts; hold to record and release to process, plus an accessible toggle. States: idle, listening, processing, ready, error, canceled. Mic waveform only while recording; ripple or still cue while processing. Make text available in a test editor without focus stealing; when supported insertion is unavailable use explicit copy. Verify press/release, autorepeat, cancellation, clipboard behavior, repeated dictations, idle resource use, scaling, multi-monitor and reduced motion on real Hyprland. Keep Android's droplet unchanged.

## Stage 3 · Transcript workspace and parity

Import synthetic WAV/MP3/M4A and a video with audio; report video without an audio track. Decode to mono 16 kHz, in bounded pieces; do not hold a long recording unbounded in memory. Show progress, cancellation, retries, timestamp views and Unicode editing. Validate RTL and bilingual export to TXT, Markdown and Word with an existing format-compatible implementation where possible. Verify persistence/resume policy, privacy and deletion. Audit Android features individually: model packs and language routing, silence and transcript guard, profiles/self-hosted connection, optional cleanup and network fallback, dictionary and snippets, local opt-in history, import/export, and platform-specific presets or selected-text commands. Prefer a single model manifest, common transcript/job schema and shared behavior fixtures; record deliberate OS exceptions. Run Android lint/unit tests and verify existing Android behavior.

## Stage 4 · Windows native QA

Use the same desktop app and core with independent native hotkey, focus, clipboard, audio and overlay adapters. Package x64 without assuming a developer toolchain; carry notices and third-party licenses. Verify install/start, capture, paste/fallback, edit/export and accessibility against a clean editor on the offline homelab Windows VM. Prefer synthetic input injected through an app-owned test path without reading personal data. Record any VM limitation separately; no download CTA until candidate is actually tested.

## Stage 5 · Website and release candidate

Update the existing static website and README in the same repository: Android/Linux/Windows availability, platform requirements, offline-by-default and explicit server option, correct screenshots, exact asset links and checksums. Keep Android releases intact. Check responsive layout (320 px and desktop), keyboard navigation, contrast/reduced motion, broken links, Pages workflow and visual fidelity. Build deterministic/versioned Linux and Windows release artifacts through CI where practical; smoke-test artifacts actually intended for distribution. Prepare notes, known limitations and rollback/uninstall guidance. Only expose real tested downloads; no public publish if owner approval is still required.

## Backlog after the first working desktop release

- Meeting/class audio import uses the workspace above. Optional live sessions need explicit opt-in, recording indicator, participant-consent reminder, foreground stop, and OS-specific microphone/system-audio support. Never promise automatic meeting join, background recording or access to another app's audio. Use synthetic long-form recordings before exposing live mode.
- Larger models are optional, downloaded explicitly or configured through a user-controlled server. Compare accuracy and hardware cost; keep TinyASR as the default.
- Subtitle export (SRT/VTT) needs valid timestamp and RTL fixtures. Translation is a separate opt-in step with explicit language choice and data-flow disclosure. Add shared behavior to both Android and desktop where supported and note any OS-specific limitations.

## Checkpoint

- Baseline: Android main at `46f2a0e` when the desktop worktree was created; website deploys from `website/` via existing Pages workflow.
- Gate 1 Linux engine smoke: **PASS on Omarchy x86-64 / Intel i5-8365U**. Built pinned vendored TinyASR ABI 8, verified compressed SHA-256 for en-ru-uk (Android's English-only default), en-fa (Persian) and Silero VAD. Generated fixtures with signed Arch eSpeak NG 1.52.0 and converted with FFmpeg. The real native probe recognized expected words and returned valid timestamps in both languages; silence emitted no words and corrupt model/unsupported language/odd-length PCM were rejected. English: 4.92 s input, 0.789 s wall; Persian: 7.13 s input, 0.697 s wall; maximum child RSS across those runs 126,040 KiB. This is a synthetic fixture smoke check, not a general accuracy or Handy benchmark. In exploratory testing the bilingual pack's English path returned no words for this synthetic clip, while Android’s default English pack worked; do not default desktop English-only profiles to en-fa. Windows execution remains for Gate 4.
- Gate 2: next, Omarchy push-to-talk and native edge panel. Do not mark it complete until the real panel, shortcuts and release path pass.
- Gate 2 engineering integration evidence: Qt panel built; native Hyprland `dewtype-edge` layer observed at 328×330 logical, window-only captures visually checked at 125% scaling. The real audio path transcribed a synthetic WAV fed through an isolated PipeWire/Pulse null sink + remapped source, then unloaded test devices; default devices checked unchanged. Offscreen and Wayland controller cancel/restart passed. Private D-Bus fake portal confirmed session binding, activation, duplicate press suppression and release into the real recognizer. Isolated Sway clipboard accepted panel output; no host clipboard touched. Explicit network model download checked both model packs and VAD byte-for-byte against independently verified references. Host physical-key binding and cross-desktop portability still need release QA; no real keybinding or app has been installed.

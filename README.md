# Dewtype

[![Android CI](https://github.com/PouryaFA81/Dewtype/actions/workflows/android.yml/badge.svg)](https://github.com/PouryaFA81/Dewtype/actions/workflows/android.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-2FA791.svg)](LICENSE)
[![Latest release](https://img.shields.io/github/v/release/PouryaFA81/Dewtype?color=7FE0CC)](https://github.com/PouryaFA81/Dewtype/releases/latest)
[![PRs welcome](https://img.shields.io/badge/PRs-welcome-7FE0CC.svg)](CONTRIBUTING.md)

Android voice dictation with a floating bubble. Speak into any text field in any app. By default speech is recognised **on your phone** with a language pack you download once; using a speech-to-text server **you** run is optional. There is no cloud STT.

Dewtype is an independent Android app inspired by [cjpais/Handy](https://github.com/cjpais/Handy); not affiliated. The recording → VAD → speech-to-text → optional LLM cleanup → insert-text pipeline follows Handy's design (MIT). See [NOTICE](NOTICE).

Website: [pouryafa81.github.io/Dewtype](https://pouryafa81.github.io/Dewtype/). Download the signed APK from [GitHub Releases](https://github.com/PouryaFA81/Dewtype/releases/latest).

**Status:** early open-source release (v0.4). Signed APKs are published on GitHub Releases for each version tag. CI builds a debug APK for every pull request. Not a Play Store build.

## Features

- **Floating dictation bubble** over other apps (no custom keyboard). Tap or hold to record; shows only when the keyboard is open by default; optionally auto-stop when silence is detected.
- **Text insertion** via an Accessibility Service: `ACTION_SET_TEXT` with cursor handling, then a verified clipboard + `ACTION_PASTE` fallback for fields that ignore `SET_TEXT`. A toast explains the failure if both methods fail.
- **Self-hosted STT** through any OpenAI-compatible `POST {base_url}/v1/audio/transcriptions` endpoint, plus **optional LLM cleanup** via `POST {llm_url}/v1/chat/completions` (filler removal and punctuation). Cleanup falls back to the raw transcript on error or after 3 seconds.
- **Connection profiles** you can switch from Settings, a long-press on the bubble, or the Quick Settings tile: Tailscale / private HTTP, local-network HTTP, or public HTTPS.
- **Authentication:** none, bearer API key, HTTP Basic, or a custom header. Secrets stay in EncryptedSharedPreferences. Profiles can be exported without secrets.
- **Silence guard:** recordings without enough detected speech (about 0.3 s) are not sent to the server, so silence is not transcribed into invented text.
- **Custom dictionary** (hinted to STT and cleanup) and **snippets** (a trigger phrase expands to saved text).
- **English and Persian (fa)**, with RTL, Persian letter, and ZWNJ handling. Language can be auto-detect, English, or Persian.
- **Basic command mode:** if text is selected when you start recording, the transcript is sent as an instruction to rewrite that selection (requires a cleanup LLM endpoint).
- First-run onboarding for required permissions, including help for the Android 13+ “restricted settings” prompt on sideloaded builds.
- An in-settings **Last Dictation (Debug)** panel, kept in memory only and cleared when the process dies.

Added in v0.5:

- **On-device speech recognition by default**, with [tinyasr](https://github.com/dkaraush/tinyasr) (GPL-3.0-or-later, Zipformer2) built into the app. First run asks for your languages and downloads the matching pack (about 30 to 37 MB each). Audio never leaves the phone, and it works offline.
- **Supported languages on the phone:** English, Russian, Ukrainian, Spanish, Italian, Portuguese, French, German, Polish, Czech, Slovak, Turkish, Azerbaijani, Arabic, Persian, Hindi, Marathi, Urdu, Uzbek, Khmer, Indonesian, Malay and Chinese, in 12 packs. Packs are pinned to one tinyasr commit and checked by SHA-256; download, cancel and delete them in Settings → Language packs.
- **Each profile picks its engine:** On this phone or Own server. The server fields appear only for Own server. Existing server profiles keep working unchanged. Auto-detect across enabled profiles and the transcript filter work with both engines.
- **License:** Dewtype is now GPL-3.0-or-later (see [License](#license)).

Added in v0.4:

- **Filter bad transcripts:** collapses runaway repeats and drops words in a script outside your selected languages (on by default).
- **Profile-first Settings:** each profile shows its languages, model and cleanup, with an on/off switch. Two enabled profiles auto-detect the language and route cleanup to the matching one; one enabled profile locks that language.

Added in v0.2 and v0.3:

- **Bubble appearance:** size, opacity and shrink-to-dot with a live preview; tap or **Hold to talk**.
- **Dictionary and Snippets** screens, grouped Settings, and a short first-run tip.
- **Protection for sensitive fields:** the droplet hides and Dewtype never records, inserts or reads text in password, card, PIN and one-time-code fields.
- **Session limit** (default 5:00) with a warning and a longer server read timeout for long audio.
- **Cleanup rules:** self-correction, spoken punctuation and numbered lists, switchable per language (English on, Persian off by default).
- **Writing styles** for Personal, Work, Email and Other apps, in English and Persian, with previews.
- **Optional local history** with a word count, **quiet-speech controls** (input gain and sensitivity), and **export or import** of dictionary, snippets, profiles and settings as JSON (secrets excluded unless you opt in).
- F-Droid metadata is in `fastlane/`; see [docs/FDROID.md](docs/FDROID.md).

## Screenshots

Screenshots will be added after the design pass.

## Compatible servers

On-device profiles need no server. For an Own server profile, point Dewtype at a server you control that implements the OpenAI-compatible APIs above. In practice that includes stacks such as **Speaches** (faster-whisper) for STT and **Ollama**, or any other OpenAI-compatible chat endpoint, for optional cleanup. The default STT model name is `whisper-large-v3-turbo` and is configurable.

URL rules enforced by the app:

- `https://` is allowed for any host.
- Plain `http://` is allowed only for localhost, RFC1918 LAN ranges, Tailscale `100.64.0.0/10`, `*.ts.net`, and `*.local`. Public hosts must use HTTPS.

You can optionally trust a user-installed CA per profile. Vendor cloud STT SDKs are not supported.

## Privacy

- Audio and transcripts go only to the server URLs you configure. The app includes no analytics, telemetry, crash reporters, or Google Play services.
- The Accessibility Service is limited to inserting text into the focused field and reading the current selection for command mode. It does not read, store, or send other screen content.
- API keys and passwords are stored in EncryptedSharedPreferences. Connection-profile exports omit secrets.

## Permissions

| Permission | Why it is needed |
| --- | --- |
| Microphone | Record dictation audio. |
| Display over other apps (overlay) | Show the floating bubble above the app you are typing in. |
| Accessibility | Find the focused text field and insert text, or read the current selection for command mode. No other screen content is used. |
| Notifications / foreground service | Keep the bubble and recorder alive while you dictate. |
| Ignore battery optimizations (requested) | Reduce the chance the system will kill the bubble service. |
| Internet | Reach only the STT and LLM URLs you configure. |

## Build

Requirements: **JDK 17** and an Android SDK with **API 35** (minimum SDK 26).

```bash
./gradlew testDebugUnitTest
./gradlew assembleDebug
```

The debug APK is written to `app/build/outputs/apk/debug/app-debug.apk`. CI runs the same tasks and uploads the APK as an artifact. For a manual test plan, see [TESTING.md](TESTING.md).

## Documentation

- [SPEC.md](SPEC.md) — product spec and backlog
- [TESTING.md](TESTING.md) — manual test steps
- [CONTRIBUTING.md](CONTRIBUTING.md) — how to build, test and send a pull request
- [SECURITY.md](SECURITY.md) — reporting vulnerabilities
- [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md)
- [AGENTS.md](AGENTS.md) — rules for coding agents
- [NOTICE](NOTICE) — attribution for Handy-inspired pipeline design and prompts

## License

Dewtype is free software, released under the [GNU General Public License v3.0 or later](LICENSE) (GPL-3.0-or-later). Versions up to 0.4.0 were released under the MIT License; those releases stay MIT. Third-party notices (the MIT-licensed Handy design and others) live in [NOTICE](NOTICE), and the dependency license audit is in [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).

## Contributing

Contributions are welcome. Start with [CONTRIBUTING.md](CONTRIBUTING.md) and look for issues labelled [good first issue](https://github.com/PouryaFA81/Dewtype/labels/good%20first%20issue).

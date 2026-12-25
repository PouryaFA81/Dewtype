# Desktop native engine probe

Run on x86-64 Linux with a C++20 compiler, Rust, Qt 6 Core development files, Python 3, eSpeak NG and FFmpeg. The probe is an offline test, not a public app. It reads bounded signed 16-bit mono little-endian raw PCM at 16 kHz, then outputs Unicode timed words as JSON.

1. In an isolated working directory, obtain `en-ru-uk.tzf.gz`, `en-fa.tzf.gz` and `silero_vad.onnx.gz` from the Android catalog in `app/src/main/java/app/dewtype/engine/ModelPacks.kt`. Check each compressed file's pinned SHA-256 and exact size against the catalog before unpacking. The expected expanded names are `en-ru-uk.tzf`, `en-fa.tzf`, and `silero_vad.onnx`.
2. Generate these deterministic synthetic fixtures in that directory; do not commit generated audio or models:

   ```sh
   espeak-ng -v en-us -s 140 -w en.wav 'The library opens at nine in the morning. Please bring your notebook.'
   espeak-ng -v fa -s 125 -w fa.wav 'سلام. امروز هوا خوب است. لطفا کتاب خود را بیاورید.'
   for language in en fa; do
       ffmpeg -v error -i "$language.wav" -ac 1 -ar 16000 -f s16le "$language.s16le"
   done
   ```

3. From the repository root:

   ```sh
   build="$(mktemp -d)"
   desktop/qa/build-native-probe.sh "$build"
   python3 desktop/qa/smoke.py "$build/dewtype-recognize" "/path/to/fixtures"
   ```

The smoke test checks expected anchor words rather than clinical or benchmark accuracy, UTF-8, monotonic timestamps, silence, corrupt pack, unknown language, and malformed samples. It uses Android's English-only default pack for English and the en-fa pack for Persian.

## Edge island movement

Run the CTest `edge-placement` for logical-coordinate clamping and isolated settings persistence. Build with `-DDEWTYPE_FIXTURE_MODE=ON` to exercise the real QML grip without dictating: use a temporary empty/silent PCM fixture and isolated XDG config/data paths, and run `dewtype --fixture silent.s16le --qa-edge-shot edge.png --qa-edge-drag --still`. It checks the four action positions and equal-sized move handle, expanded live drag, right-click switching, and a still-idle dictation backend. Add `--qa-edge-cursor-feed` under offscreen or native Wayland to exercise the Hyprland global cursor IPC using a temporary local mock socket and verify cross-edge motion before release and that requests stop after release. Native Wayland tests can additionally inspect only the `dewtype-edge-qa` layer through Hyprland for actual mid-drag surface movement. Offscreen does not prove physical compositor interaction. The release build does not include these fixture options.

## Unified workspace

With a silent PCM fixture and isolated config/data paths, run `dewtype --fixture silent.s16le --qa-workspace-shot TEMP_DIRECTORY --windowed --still` to render File transcription and Dictation and exercise compact → normal → compact without replacing the selected page. On Hyprland, install the optional app-specific rule for native geometry testing. Use the existing media QA entry point to verify imports, editable transcript and exports after layout changes.

# Dewtype Windows x64 build for testing

This is a build artifact, not a published release or an installer. Extract the whole folder before running dewtype.exe. Candidate builds have no fixture injection options. The separately named fixture QA build is for synthetic tests only. Neither build changes the default app, creates an auto-start entry or installs a system service.

- Windows 10/11 x64; UI and offline recognition use the supplied runtime. Language packs and the VAD are intentionally separate. Point --models at a folder containing verified, unpacked model files if testing with no internet.
- For local audio and video imports, provide a trusted FFmpeg installation with ffmpeg.exe on PATH. No FFmpeg executable is included in this build artifact. Qt's included media plugin dependencies are not the FFmpeg command-line program.
- Hover over the edge notch to open the island, or click its pin to keep it open. The sliders button opens dictation settings. Use \`--windowed\` for a normal window. On Windows, **Ctrl+Alt+Space** is an opt-in hold shortcut enabled from Dictation settings. Use the panel buttons if Windows reports a conflict. Windows uses explicit copy and paste; it does not inject text into other apps.
- Exit the app and delete the extracted folder to remove the program. Files explicitly exported by the user remain. App-local verified models, draft and optional history are separate application data.
- SOURCE-COMMIT.txt and APP-SHA256.txt identify the source and executable for this artifact.

## Bundled components

Dewtype and TinyASR are GPL-3.0-or-later; source and notices are in the same repository at the stated commit. Qt open-source 6.8.3 runtime components are deployed dynamically; see the Qt module licenses and corresponding source at https://download.qt.io/archive/qt/6.8/6.8.3/single/. Qt Multimedia's media dependencies are from that Qt distribution. zlib is under the zlib license (https://zlib.net/zlib_license.html). The Microsoft Visual C++ app-local redistributable files are from the Visual Studio toolchain. Treat this artifact as QA-only until a real VM test and a distribution notice/asset review pass.

# Dewtype Desktop 0.2.0 preview for Windows x64

This unsigned, portable preview does not register an installer, autostart entry, or system service. Extract the entire ZIP before running **dewtype.exe**. Install Microsoft's [official x64 Visual C++ Redistributable](https://aka.ms/vc14/vc_redist.x64.exe) if it is not already present. Windows 11 x64 is the tested platform. Use a trusted, separately installed FFmpeg executable on PATH for file imports; it is not required for live dictation.

- Hover over the edge notch to open the island. Pin it to keep it open, drag the move handle along the edge, or right-click it to switch sides. Launch Dewtype again to open the compact workspace; its expand/compact control switches to a regular window. Use --windowed to start with a normal workspace.
- Enable Ctrl+Alt+Space in Dictation settings for push-to-talk, or use the panel buttons. Windows uses explicit copy and paste.
- Download a verified language pack once. English/Persian Auto-detect needs both packs. For offline setup, point --models at a folder with verified, unpacked packs.
- Removing the portable folder leaves separate application data and anything you exported. History and own-server dictation are off by default.
- SOURCE-COMMIT.txt identifies the build source; APP-SHA256.txt checks the executable. Verify the whole ZIP using the release checksums.

## Bundled components

Dewtype and TinyASR are GPL-3.0-or-later. The exact source is in the [desktop release tag](https://github.com/PouryaFA81/Dewtype/tree/desktop-v0.2.0); the Windows build recipe is in .github/workflows/desktop-windows.yml. See LICENSE and NOTICE. Qt 6.8.3 components are used under their open-source licenses; their unmodified corresponding source and module license/third-party notices are in the [Qt 6.8.3 source archive](https://download.qt.io/archive/qt/6.8/6.8.3/single/). Qt libraries are separate, dynamically linked DLLs, which may be replaced by compatible, modified versions. See the Qt-licenses directory. zlib is dynamically linked; see zlib-LICENSE.txt and vcpkg's zlib port (the Windows CI build log records the version). No Microsoft redistributable or FFmpeg libraries are included.

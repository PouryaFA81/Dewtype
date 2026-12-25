# Dewtype Desktop 0.2.0 preview for Omarchy/Arch

This native preview was built and tested on Omarchy x86-64 with Qt 6.12.1 and glibc 2.44. It is not a universal distribution-independent Linux binary. Extract the complete archive and run bin/dewtype, keeping bin/dewtype-recognize beside it.

On Arch/Omarchy: Qt 6 Base, Declarative, Multimedia, Wayland and SVG, LayerShellQt, zlib, and a normal GPU-backed Wayland session are expected. Install the distribution's trusted FFmpeg for audio or video files and \`wl-clipboard\` for copy from the non-focus-stealing panel, and \`wtype\` for optional focus-checked shortcut paste on Hyprland. Use --windowed to run as a normal window if the edge panel is unavailable. No compiler, Android SDK, speech server or system-wide installation is required to run on the tested machine.

Choose a language and download its verified model once, or use --models with an existing verified model folder. After that, recognition is offline unless you explicitly enable the optional own server for dictation. Android is unaffected. Deleting the extracted folder removes the portable program but not its separate model folder, preferences, optional history/draft, or user exports.

The first launch shows the edge widget; launch again to open the workspace. Drag its four-way handle to move it; Hyprland supports live switching to the opposite edge. Use the workspace expand/compact control to switch between regular and compact windows. For Hyprland 0.55+, the included `integrations/hyprland.lua` under the documentation directory is an optional user rule for floating geometry and no duplicate titlebar. Load it after your existing window rules; the program does not change your compositor configuration.

# Dewtype feature parity and release gates

The desktop port and Android share the pinned TinyASR engine and model catalog. A feature is checked only after exercising its real platform entry point; an implementation alone is not a pass.

| Android area | Desktop state | Must verify before claiming parity |
| --- | --- | --- |
| TinyASR packs, VAD, language hints | Fixed-language selections from Android pack catalog. English, Persian and French sampled. | Test automatic bundled language selection and multi-engine fallback; validate representative non-Latin packs per platform. |
| Hold/tap dictation and status | Native edge panel and toggle. Synthetic audio and isolated shortcut paths passed on Omarchy. | Windows registered chord and release passed in the offline VM. Verify physical microphone, user-specific Hyprland binding and additional multi-monitor scaling before widening support. |
| Inserting text | Explicit copy, not system-wide input injection. | Windows copied synthetic text through the system clipboard, and isolated Wayland copy passed. Desktop keeps explicit copy instead of Android accessibility insertion. |
| Files, timestamps, exports, resume | Native editable transcript, local opt-in draft and TXT/Markdown/DOCX. | Windows VM and Linux verified synthetic imports/exports and recovery. Windows requires an installed local FFmpeg; Linux tested on Omarchy. |
| Transcript and silence guards | TinyASR VAD and fixed-language text guard; shared Android cases. | Automatic routing/suspicion fallback and a full Android build regression still need verification. |
| Profiles | Named offline presets with persisted selection; separately enabled session-only own-server dictation passed a localhost mock. | Recheck privacy UX, TLS, and fallback on packaged builds; richer Android authentication/profile formats and server-backed files are still different. |
| Dictionary, cleanup, writing styles and snippets | Local dictation snippets and optional dictionary prompts and transcript cleanup on the explicitly selected own server. TinyASR remains unchanged. | Verify packaged TLS and failure behavior, additional writing styles, and Android dictionary/settings interchange. |
| History and backup | Optional on-device history for up to 200 final dictations, plus a separate opt-in file draft. | Verify packaged history cleanup and design compatible settings backup with secrets excluded. |
| Bubble, Quick Settings tile, selected-text commands | Native desktop edge panel/shortcuts instead of Android's bubble/tile. | Decide supported platform-native equivalents; no wider accessibility grant or hidden capture. |
| Input, audio tuning and appearance | Limited mic defaults and edge/still/solid switches; motion tested on Omarchy. | Verify device choice, visible permission failures, text magnification, multi-monitor and keyboard navigation on shipped builds. |

Meeting/class file transcription is already covered by local media import. Live capture, larger model options and subtitle translation remain later work. Do not claim them or cross-platform parity on the website until tested.

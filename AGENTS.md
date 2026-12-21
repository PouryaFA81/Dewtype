# Rules for coding agents

- Build exactly what SPEC.md says. Ask in an issue before adding scope.
- The Accessibility Service is only for inserting text into the focused field and reading the selection; never read, store, or send other screen content.
- Kotlin only. No cloud SDKs, no Firebase, no analytics.
- Never commit secrets, real server URLs, or API keys. Configure servers at runtime in the app settings.
- Work on a branch, open a PR, keep PRs small, and keep CI green (`assembleDebug` + unit tests).
- License: GPL-3.0-or-later (since 0.5.0). New dependencies must be GPL-3.0-compatible (MIT, BSD, Apache-2.0, LGPL, GPL-3); no GPLv2-only code. Record them in docs/THIRD_PARTY.md.
- Handy-derived prompts or code: keep MIT attribution in NOTICE.
- Keep TESTING.md up to date with exact steps for a human to test on a phone.

## Owner-approved desktop port

Follow [the desktop roadmap](docs/DESKTOP_ROADMAP.md) for the desktop scope and
sequential test gates. The Kotlin-only rule and Android-only requirements in
SPEC.md still apply to Android application code, not the new desktop subtree
and shared desktop test tools. Keep the desktop port and site updates in this repo.

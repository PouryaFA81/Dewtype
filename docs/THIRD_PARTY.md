# Third-party components and licenses

Dewtype is GPL-3.0-or-later. Every component below is compatible with it. MIT, BSD and Apache-2.0 code can be
combined into a GPL-3 work (Apache-2.0 is compatible with GPL-3, not GPL-2). Nothing here is GPLv2-only.
Audit date: 2026-12-05 (release runtime classpath plus test tooling, bundled resources and vendored code).

## App runtime (in the APK)

| Component | Version | License |
|---|---|---|
| AndroidX (core, lifecycle, activity, savedstate, datastore, security-crypto, collection, annotation, emoji2, startup, profileinstaller, tracing, arch-core, concurrent, autofill, customview, interpolator, graphics, versionedparcelable) | via Compose BOM 2024.12.01 and the versions in `gradle/libs.versions.toml` | Apache-2.0 |
| Jetpack Compose (ui, foundation, animation, runtime, material, material3, material-icons-extended) | BOM 2024.12.01 | Apache-2.0 |
| Kotlin standard library | 2.0.21 | Apache-2.0 |
| kotlinx.coroutines | 1.9.0 | Apache-2.0 |
| kotlinx.serialization | 1.7.3 | Apache-2.0 |
| OkHttp | 4.12.0 | Apache-2.0 |
| Okio | 3.6.0 | Apache-2.0 |
| Tink (Android), pulled in by security-crypto | 1.8.0 | Apache-2.0 |
| Gson, pulled in by Tink | 2.8.9 | Apache-2.0 |
| Guava listenablefuture | 1.0 | Apache-2.0 |
| JetBrains annotations | 23.0.0 | Apache-2.0 |

## Build and test only (not shipped)

| Component | License |
|---|---|
| Android Gradle Plugin 8.7.3, Kotlin Gradle plugins 2.0.21 | Apache-2.0 |
| JUnit 4.13.2 | EPL-1.0 (test only, not distributed in the APK) |
| Robolectric 4.14.1 | MIT |
| Roborazzi 1.32.0 | Apache-2.0 |
| OkHttp MockWebServer 4.12.0, kotlinx-coroutines-test 1.9.0, Compose ui-test | Apache-2.0 |

## Resources and design

| Item | Source | License |
|---|---|---|
| Launcher icon, droplet artwork, website images | Made for Dewtype | Project license |
| Material icons | Google, via material-icons-extended | Apache-2.0 |
| Fonts | None bundled; the app uses system fonts | n/a |
| Pipeline design and cleanup prompt structure | Inspired by [Handy](https://github.com/cjpais/Handy) by CJ Pais | MIT, notice kept in NOTICE |

## Contributors

All commits and merged pull requests up to 0.4.0 are by the project owner, so the relicense needs no outside consent.
Outside MIT code can still be included later, keeping its notice in NOTICE.

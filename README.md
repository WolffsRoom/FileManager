<p align="center">
  <img src="Release/Logo%20preta.png#gh-light-mode-only" alt="File Manager for PlayStation Vita" width="700">
  <img src="Release/Logo%20branca.png#gh-dark-mode-only" alt="File Manager for PlayStation Vita" width="700">
</p>

<p align="center">
  <em>A native file manager for PlayStation Vita, built with Sony's ScePaf interface.<br>
  Not just a file manager. A true Vita experience.</em>
</p>

<div align="center">
  <a href="https://github.com/WolffsRoom/FileManager/tree/test"><img src="https://img.shields.io/badge/DEVELOPMENT-v1.06-377bb5?style=for-the-badge" alt="Development version 1.06"></a>
  <img src="https://img.shields.io/badge/BRANCH-test-4c9aff?style=for-the-badge" alt="Test branch">
  <img src="https://img.shields.io/badge/PLATFORM-PS%20VITA-6f42c1?style=for-the-badge&amp;logo=playstation&amp;logoColor=white" alt="PlayStation Vita">
  <a href="LICENSE"><img src="https://img.shields.io/github/license/WolffsRoom/FileManager?style=for-the-badge&amp;color=2ea44f" alt="GPL-3.0 license"></a>
</div>

## Overview

**File Manager** is a PlayStation Vita file browser built with **ScePaf**, the framework used by the console's native applications. It carries forward file-management components from [FMVita](https://github.com/WolffsRoom/FMVita) and [VitaShell](https://github.com/TheOfficialFloW/VitaShell), with its own interface and Title ID, `FILEMGR01`.

The current development snapshot is **v1.06 on the `test` branch**, updated December 14, 2026. This source update does not publish a tagged release or a VPK download. The native LiveArea update-button integration is still under development; it must not be confused with the working local background installer described below.

- [Features](#features)
- [Installation and requirements](#installation-and-requirements)
- [Background installation and diagnostics](#background-installation-and-diagnostics)
- [Controls](#controls)
- [Building from source](#building-from-source)
- [Validation and limitations](#validation-and-limitations)
- [Architecture](#architecture)
- [Credits](#credits)

## Features

### Browser and interface

- Native ScePaf lists, dialogs, transitions, sounds and touch controls.
- Storage overview, natural sorting, search, folder favorites and file details.
- Multiple selection with native-style checkboxes and copy, move, paste, cancel, rename, delete and folder creation.
- Optional recent history limited to 15 entries, SHA-1 calculation and SFO inspection.
- Normal, Reduced and Compact interface sizes; configurable text size, menu opacity and thumbnails for images, VPKs and supported music covers.
- Optional image-folder gallery with per-item navigation and a temporary Gallery/List switch.
- Color themes, solid or image backgrounds, slideshows and configurable transitions. Custom backgrounds live in `ux0:data/FileManager/background/`.
- Custom icon/LiveArea asset themes through `ux0:data/FileManager/themes/Custom/` (`icon0.png`, `bg0.png`, `pic0.png`, `startup.png`). These are packaged into a VPK for confirmed reinstallation, rather than replacing the running executable in place.
- Portuguese (Brazil), English, Spanish, French and German language options, with English fallback for newer strings.

### Files, archives and media

- Text preview/editing and a separate hexadecimal/crash-dump viewer.
- Image and animated GIF previews, zoom/pan, full-screen viewing and configurable opening/closing animations.
- MP4 preview through SceAvPlayer, subject to the Vita's supported formats.
- MP3, OGG and AT9 audio playback, cover art, metadata, progress/seek, playlists and a minimized player within File Manager.
- Cover and Vinyl player views, animated waveform and a screen-protector view.
- Metadata editing for supported audio formats. Selecting one square image and MP3 files offers artwork merging.
- Music/video export to the native Vita media libraries.
- ZIP, 7z and VPK creation; archive browsing/extraction, including ZIP, VPK, RAR, 7z, TAR and supported compressed streams. RAR is extraction-only. A VPK is a ZIP container; giving an arbitrary folder a `.vpk` extension does not make it installable.
- Optional PFS mounting, USB storage choices, app-folder installation and LiveArea refresh for eligible unregistered apps. Already-installed application folders are protected from the folder-install action.

### Connectivity and packages

- FTP with transfer/activity reporting and bounded client resources.
- Rear-camera QR scanning and confirmed URL downloads to Downloads. Downloaded VPKs can be offered for installation.
- App-side HTTPS uses curl with pinned Mbed TLS and a public Mozilla CA bundle. This does not replace the Vita browser's TLS stack.
- VPK identity, version, icon and name preview, including an optional title change before installation.
- Local foreground installation, background installation, batch installation and File Manager self-update.

## Installation and requirements

Use a development VPK supplied for testing, or build this branch. There is currently no new tagged release advertised by this README.

1. Transfer the VPK to the Vita by USB or FTP.
2. Install with VitaShell or another compatible installer.
3. Open **File Manager** from LiveArea.

The tested environment is **firmware 3.65 with HENkaku/taiHEN** and the permissions needed to load homebrew modules. The background installer uses version-specific SceShell interfaces; compatibility with another firmware must be validated rather than assumed.

The VPK bundles `module/bginstaller_v9.suprx`, the local installation service. Local VPK installation does **not** require Download Enabler, VitaHomebrewUpdate or a separately installed LiveAreaPlus. A compatible already-resident service is reused; changing resident service revisions may require a reboot. The latest queue-history fix changes the app, not the resident module.

The default build uses the native application profile. This allows suspension/resumption alongside other applications, but does not guarantee coexistence with every memory-extended homebrew. FTP and media activity pause when File Manager leaves the foreground and resume when it returns; the resident installation service has a separate lifetime.

## Background installation and diagnostics

**Settings → Install VPK in LiveArea** offers:

| Option | Behavior |
| --- | --- |
| Only from 100 MB (default) | VPKs at least 100 MiB use the background queue; smaller packages install in the app. |
| Any VPK | All confirmed VPK installations use the background queue. |
| Disabled | Ordinary VPKs install in the app. |

**File Manager self-updates always use LiveArea**, including when this option is disabled. The app closes after publishing its task so that its executable can be replaced. On the next launch, the installed build is checked against the update receipt. Closing alone is not proof that an update succeeded.

Local installation does not require Wi-Fi or an HTTP download. A single resident worker owns the durable queue, private source capture, CRC-checked extraction and promotion. Batch preparation finishes before its tasks are released, and the summary distinguishes completed installations from tasks merely sent to LiveArea. While a task is active, a separate preparation request cannot reuse its shared staging area; use **Install All** for a batch.

**Settings → Installation diagnostics** provides:

- **Check module:** requests a fresh compatible service response, loading the bundled helper if necessary; file presence alone is not reported as success.
- **View installation queue:** shows preparation, queued, installing, completed, failed and invalid-record counts without deleting or replaying tasks.
- **LiveAreaPlus:** queries the optional plugin's local status, with a two-second timeout. A configured capability is not treated as hardware-validated functionality.

These checks run outside the UI task. Results are also written to `ux0:data/FileManager/install-diagnostic.log`; installation phases are logged in `ux0:data/FileManager/bginstall.log`.

The latest source corrects **C1-2738-0** caused by historical queue directories with neither `job` nor `job.bak`. Only confirmed absence is ignored; active tasks and real access/read errors are still detected. If upgrading from the affected build, close File Manager completely and install the corrected VPK through VitaShell, because that build can block its own updater.

See the [background-installation and self-update integration guide](docs/integracao-instalacao-livearea.md) for the current protocol, ownership rules, recovery and what another project must adapt.

### LiveAreaPlus status

[LiveAreaPlus](https://github.com/WolffsRoom/LiveAreaPlus) is a separate project intended to unify optional per-app search customization, native update discovery, downloads and installation. File Manager carries an optional `sce_sys/liveareaplus.ini` profile and experimental client code. Plugin activation/migration is not exposed as a finished feature.

The native update controller, browser-download replacement and generic multi-app resident download API are **not yet complete or validated end to end**. The existing local installation service must not be advertised as a finished replacement for all three legacy plugins. Customizing the native magnifier is optional and independent of update support.

## Screenshots

These screenshots document earlier layouts; they are not captures of every current v1.06 screen.

<p align="center">
  <img src="Release/Screenshots/Main%20menu.png" alt="Storage overview, earlier development layout" width="49%">
  <img src="Release/Screenshots/Functions.png" alt="File operations, earlier development layout" width="49%">
</p>

## Controls

| Control | Action |
| --- | --- |
| Cross / touch | Open focused item |
| Circle / lower-left button | Back |
| Triangle | Context actions for the focused item |
| Lower-right `...` | Folder-level menu: new folder, connections, sorting, settings |
| Square / hold touch | Mark or unmark an item |
| Select | Configured FTP, QR or USB action |
| Start | Folder search |
| D-pad / analog | Navigate; gallery uses individual cells |
| L / R | First/last item, or previous/next file in supported previews |

## Building from source

Use the standard hard-float `vitasdk/vitasdk:latest` Docker environment and Python 3. The source tree includes the pinned curl/Mbed TLS prefix, sources, licenses and rebuild instructions, plus the vendored TagLib, libatrac9 and FTP changes required by this snapshot.

```bash
sh scripts/build.sh Release v1.06-test
```

The VPK is written to `build/FileManager.vpk` and archived under `scripts/build/vpk/v1.06-test/` with a timestamp. These archives are local build outputs, not a promise of a public release.

For a direct CMake build inside the VitaSDK environment:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
```

The default native profile reserves an 80 MiB total budget with a 16 MiB physical subset. `FM_NATIVE_PROFILE=OFF` selects the alternate application profile; `FM_NATIVE_MEMORY_KIB` and `FM_NATIVE_PHY_KIB` control native budgets. Changing them requires hardware validation.

The hard-float ScePaf ABI, `-mword-relocations`, isolated TagLib ABI and the module-gap linker script are part of the build. No Sony RCO compiler is required: `tools/rcoc.py` produces the interface resources.

`FM_SHARED_DATA_SERVICE` is OFF by default and requires a separate matching LiveAreaPlus source tree when enabled. Optional `FM_LIVEAREAPLUS_BINARY` / `FM_LIVEAREAPLUS_PROBE_BINARY` inputs are for paired development artifacts; neither is required for an ordinary build, and supplying a binary does not validate or activate its features. See the [HTTPS dependency rebuild instructions](third_party/curl-mbedtls/README.md).

## Validation and limitations

The latest development VPK passed ARM compilation and package checks for ZIP CRCs, SFO identity, bundled resources and module pairing. Targeted host regressions cover installation routing, source proofs, deferred batch publication, cancellation/recovery and queue history containing missing records. The queue-history correction reproduces a 50-directory snapshot with six missing records; its final hardware retest is still pending.

Some host tests under `tests/` use PowerShell and MSVC; media/metadata checks have separate host build instructions. Tests cover their stated cases, not every media format or plugin combination. Video compatibility/performance, low-memory coexistence, USB devices and resident-service interactions still need broader hardware testing.

Vita3K does not run this ScePaf interface. `tools/ui_viewer/` is an optional simulated layout viewer, not an emulator of the current native behavior or a substitute for Vita testing. Existing screenshots under `Release/` show earlier development layouts and may differ from this branch.

## Architecture

```text
src/                   ScePaf application, lifecycle, browser and previews
  core/                Filesystem, archives, packages, metadata and queue protocol
modules/bginstaller/   Resident SceShell installer, extraction and native progress
modules/kernel,user/   Protected-content bridges
modules/usbdevice/     USB storage support
modules/livearea/      Legacy compatibility/search bridge
resource/              Interface XML, locales, icons and theme assets
third_party/           Dependencies, licenses and portable LiveAreaPlus contracts
tools/                 RCO compiler, packaging and dependency utilities
tests/                 Host regressions and fixtures
legacy/                Reused FMVita/VitaShell components and audio engine
```

## Development history

- **v1.06:** native profile, background/self-update installation, service diagnostics, configurable routing, queue-history regression fix, gallery/preview work, audio metadata/artwork, Vinyl view, theme customization and density controls.
- **v1.0–1.05:** file-operation, selection, media, installation and LiveArea integration iterations.
- **v0.8–0.9:** animated GIF/media export, archives, app-folder installation, QR downloads and MP4 preview work.
- **v0.1–0.7:** initial native interface, file browser, previews and core operations.

Development version numbers describe source snapshots. They do not imply that a corresponding public tag or release is available.

## Credits

File Manager is possible because of the following developers, libraries, applications and reference repositories:

### Project Foundations and Interface Research

- **[TheFloW](https://github.com/TheOfficialFloW)** and VitaShell contributors - original [VitaShell](https://github.com/TheOfficialFloW/VitaShell) file-manager code, VPK workflow and system modules.
- **[WolffsRoom](https://github.com/WolffsRoom)** - [FMVita](https://github.com/WolffsRoom/FMVita), the File Manager redesign, integration and development.
- **[GrapheneCt](https://github.com/GrapheneCt)** - [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE), [NetStream](https://github.com/GrapheneCt/NetStream), EMPVA and the core ScePaf research/reference implementation used by this project.
- **[Muhammad Ibrahim / Ibrahim778](https://github.com/Ibrahim778)** - [Better Homebrew Browser](https://github.com/Ibrahim778/BetterHomebrewBrowser), used as an additional ScePaf implementation reference.
- **[ing156](https://github.com/ing156)** - [VitaPlane](https://github.com/ing156/VitaPlane), used as an interface and behavior reference; no VitaPlane UI code is included.
- **Files prototype** - the earlier local ScePaf file-manager prototype that supplied the initial LiveArea workflow and was used to validate the new architecture.

### Libraries and Toolchain

- **[TagLib contributors](https://taglib.org/)** — audio metadata and artwork editing; vendored 1.13.1 source and licenses are in `third_party/taglib/`.
- **[Thealexbarney / LibAtrac9](https://github.com/Thealexbarney/LibAtrac9)** — AT9 decoding, with upstream revision and license retained.
- **[curl contributors](https://github.com/curl/curl)**, **[Mbed TLS contributors](https://github.com/Mbed-TLS/mbedtls)** and **Mozilla** — app-side HTTPS transport and public CA data, with pinned sources, patches and notices under `third_party/`.
- **[miniz contributors](https://github.com/richgel999/miniz)** — the resident ZIP extraction backend.

- **[xerpi](https://github.com/xerpi)** - [libftpvita](https://github.com/xerpi/libftpvita) and the original libvita2d ecosystem.
- **[VitaSDK contributors](https://github.com/vitasdk)** - compiler toolchain, platform headers, stubs, packaging tools and the `vitasdk/vitasdk` build image.
- **[Tim Kientzle and libarchive contributors](https://github.com/libarchive/libarchive)** - archive extraction used by VPK installation.
- **[PNG Development Group](https://github.com/pnggroup/libpng)** - libpng image support.
- **[Jean-loup Gailly and Mark Adler](https://github.com/madler/zlib)** - zlib compression.
- **[Yann Collet and Meta](https://github.com/facebook/zstd)** - Zstandard compression.
- **[Lasse Collin and the Tukaani Project](https://tukaani.org/xz/)** - XZ Utils/liblzma.
- **[Julian Seward](https://sourceware.org/bzip2/)** - bzip2 compression.
- **[OpenSSL Project](https://www.openssl.org/)** - libcrypto.
- **[James Clark and Expat maintainers](https://github.com/libexpat/libexpat)** - Expat XML parser.
- **[Daniel Beer](https://github.com/dlbeer/quirc)** - `quirc`, used for rear-camera QR code recognition and decoding.
- **[Python Software Foundation](https://www.python.org/)** - Python runtime used by the RCO and resource tools.
- **[Pillow contributors](https://python-pillow.github.io/)** - image processing used by the LiveArea asset generator.
- **[Kitware and CMake contributors](https://cmake.org/)** - CMake build system.
- **[Docker](https://www.docker.com/)** - reproducible VitaSDK build environment.

### Validation, Assets and Development Support

- **[Vita3K contributors](https://github.com/Vita3K/Vita3K)** - firmware/resource inspection and validation environment. Vita3K does not run the ScePaf application itself.
- **[Icons8](https://icons8.com/)** - source of interface icons adapted from the Liquid Glass icon family.
- **Google Gemini** and **Anthropic Claude** - development support for debugging, analysis, prototyping and implementation.
- **OpenAI Codex** - development support, repository review and release preparation.

All third-party components remain under their respective licenses. File Manager is distributed under the [GNU General Public License v3.0](LICENSE).

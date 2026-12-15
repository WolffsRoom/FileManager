<p align="center">
  <img src="Release/Logo%20preta.png#gh-light-mode-only" alt="File Manager for PlayStation Vita" width="700">
  <img src="Release/Logo%20branca.png#gh-dark-mode-only" alt="File Manager for PlayStation Vita" width="700">
</p>

<p align="center">
  <strong>A file manager with a native PS Vita feel.</strong><br>
  Built with ScePaf, based on FMVita and VitaShell, and developed by Wolff's Room.
</p>

<p align="center">
  <a href="https://github.com/WolffsRoom/FileManager/tree/test"><img src="https://img.shields.io/badge/DEVELOPMENT-v1.06-377bb5?style=for-the-badge" alt="v1.06 development"></a>
  <img src="https://img.shields.io/badge/STATUS-WORK%20IN%20PROGRESS-4c9aff?style=for-the-badge" alt="Work in progress">
  <img src="https://img.shields.io/badge/PLATFORM-PS%20VITA-6f42c1?style=for-the-badge&amp;logo=playstation&amp;logoColor=white" alt="PlayStation Vita">
  <a href="LICENSE"><img src="https://img.shields.io/github/license/WolffsRoom/FileManager?style=for-the-badge&amp;color=2ea44f" alt="GPL-3.0"></a>
</p>

## About

**File Manager** is a file-management application designed around the PS Vita's own interface. It uses **ScePaf**, the framework behind the console's native applications, for its widgets, dialogs, sounds and transitions. The aim is to make browsing files, managing packages and viewing media feel at home on the Vita.

The project builds on [FMVita](https://github.com/WolffsRoom/FMVita), Wolff's Room's fork of [VitaShell](https://github.com/TheOfficialFloW/VitaShell), combining inherited file-management components with a new interface and additional features. Its independent Title ID, `FILEMGR01`, allows it to coexist with FMVita and VitaShell.

**Current development: v1.06, on [`test`](https://github.com/WolffsRoom/FileManager/tree/test).** The default branch still contains an earlier implementation. This README presents the ongoing project; supplied test VPKs can be newer than the published source. Features under active testing are identified below and on the [status page](docs/status.md).

### Explore the project

- [Features](#features)
- [Installation and requirements](#installation-and-requirements)
- [Background installation and self-update](#background-installation-and-self-update)
- [LiveAreaPlus](#liveareaplus)
- [Screenshots](#screenshots)
- [Controls](#controls)
- [Building from source](#building-from-source)
- [Repository structure](#repository-structure)
- [Development history](#development-history)
- [Validation and known limitations](#validation-and-known-limitations)
- [Credits](#credits)

The [documentation hub](docs/README.md) also provides dedicated [user](docs/user-guide.md), [build](docs/building.md), [architecture](docs/architecture.md) and [contribution](CONTRIBUTING.md) guides.

## Features

### Native interface and everyday navigation

- Storage overview with device capacity, free space and usage information, plus shortcuts to common folders.
- Touch, D-pad and analog navigation; item-specific context actions and a separate folder-level menu.
- Multiple selection, select/deselect all, folder-first natural sorting and folder search.
- Folder favorites and optional recent history, limited to the latest **15** accessed files/folders.
- **Normal, Reduced and Compact** interface density, configurable text size, menu opacity and navigation animations.
- Optional file details and thumbnails for images, VPK icons and supported music covers.
- Brazilian Portuguese, English, Spanish, French and German, with English fallback for newer strings.

### Files, folders and system tools

- Copy, move, paste, cancel, rename, delete and create folders, with progress and confirmation where appropriate.
- Recursive folder operations and batch actions for selected items.
- **SHA-1** calculation, file information and **PARAM.SFO** inspection.
- A separate hexadecimal/crash-dump viewer for inspecting binary content.
- Optional automatic PFS mounting for protected content, USB storage options and installation from eligible application folders.
- LiveArea refresh for eligible unregistered applications; installed folders under `ux0:app` are protected from the ordinary folder-install action.

### Archives

Browse supported archives before extracting, or extract from their context menu. Archive creation offers a format choice rather than silently changing an extension.

| Format | Create | Browse / extract |
| --- | :---: | :---: |
| ZIP | Yes | Yes |
| 7z | Yes | Yes |
| VPK | Yes | Yes |
| RAR | No | Yes, for supported archives |
| TAR and other supported compressed streams | — | Supported through the archive backend |

A VPK is a ZIP-based container, so its contents can be inspected or extracted. An arbitrary folder compressed as `.vpk` does **not** become an installable application: valid application metadata and package contents are still required. Encrypted, multipart or unusual archives need separate compatibility testing.

### Text, images and video

- Line-based text viewing/editing, separate from the binary viewer.
- Image previews with zoom, pinch/pan, full-screen viewing and previous/next navigation.
- Image-folder **Gallery** mode, per-item navigation and a temporary Gallery/List switch.
- Animated GIF previews and configurable image-preview transitions.
- **MP4 playback through SceAvPlayer**, with playback controls and supported media export.

**Newer supplied test builds** expand the editor with line copy/paste, multi-line selection, line-number navigation and Start-button search. They also add image cropping, `bg0`/`pic0`/`icon0`/`startup` size presets and a static `template.xml` preview using local assets. These additions are not yet included in the published `test` source snapshot. The XML preview does not execute links or reproduce every dynamic Shell element.

### Music player and metadata

- **MP3, OGG and AT9** playback, with metadata, embedded artwork, progress/seek and playlist navigation.
- **Cover** and **Vinyl** views, animated artwork transitions, a waveform and a minimized player inside File Manager.
- A **Protector** view, repeat/shuffle options and configurable minimize-on-back behavior.
- Metadata editing for supported audio files.
- Select **one square image and one or more MP3s** to merge that image into their embedded album artwork.
- Export supported music/video to the Vita's native media libraries.

Playback and metadata support depend on the actual codec/container and tags. Artwork support in the browser is optional; unsupported or missing covers use the file icon.

### Themes and customization

- Color themes, solid backgrounds or colors combined with background artwork.
- Custom background images and slideshows, with opacity and transition settings.
- Image backgrounds in `ux0:data/FileManager/background/`.
- Custom app-icon and LiveArea artwork through `ux0:data/FileManager/themes/Custom/`.

| Custom asset | Dimensions | Purpose |
| --- | --- | --- |
| `icon0.png` | 128 × 128 | App/bubble icon |
| `bg0.png` | 840 × 500 | LiveArea background |
| `pic0.png` | 960 × 544 | Application background artwork |
| `startup.png` | 280 × 158 | LiveArea startup image |

The asset-theme workflow validates/prepares images and generates a replacement VPK for confirmed installation. It does not replace the running executable in place. Firmware-compatible PNG encoding still matters; keep the original artwork when preparing a custom theme.

### FTP, QR and downloads

- FTP connection and transfer/activity reporting, including progress instead of only an address on screen.
- Rear-camera **QR scanning**, URL confirmation and file downloads to `ux0:Downloads/`.
- An installation offer after downloading a VPK through the app's supported flow.
- App-side HTTPS through curl/Mbed TLS and a public CA bundle. This is separate from the Vita browser's networking stack.
- Configurable **Select** action for FTP, QR or USB.

An app-owned URL download and a resident background task have different lifetimes. See [LiveAreaPlus](#liveareaplus) for the shared-service work; do not assume every download continues after File Manager closes.

### VPK management

- Preview the application **name, icon, Title ID and version** before installation.
- Optionally change the app title in its prepared PARAM.SFO before installing.
- Foreground installation, background installation, batch installation and File Manager self-update.
- Version/build comparisons distinguish an **update, downgrade or reinstall** where the required metadata is available.
- Installation receipts allow the next launch to check what was actually installed.

## Installation and requirements

1. Obtain a development VPK supplied for testing, or [build the `test` branch](#building-from-source).
2. Transfer it to the Vita by USB or FTP.
3. Install it with VitaShell, FMVita or another compatible installer.
4. Launch **File Manager** from LiveArea.

Development has focused on **firmware 3.65 with HENkaku/taiHEN** and the permissions needed to load homebrew modules. Other firmware versions require validation, particularly for the resident installer and system-facing functions.

The VPK includes the service needed for its local background installer. **Download Enabler and VitaHomebrewUpdate are not required for local VPK installation.** The published source bundles `module/bginstaller_v9.suprx`; newer paired test builds use the evolving shared LiveAreaPlus service. Those revisions must not be mixed.

A new resident-service revision can require a reboot so the code already loaded in memory is replaced. App-only updates do not automatically require one. If an older build blocks its own updater, install the replacement through VitaShell.

The default native profile supports remaining open alongside other applications within its memory budget. FTP and media are intended to pause when the app leaves the foreground and resume on return. This does not guarantee coexistence with extended-memory homebrews or every plugin combination.

## Background installation and self-update

**Settings → Install VPK in LiveArea** controls how ordinary packages are installed:

| Policy | Behavior |
| --- | --- |
| **Only from 100 MB** — default | Packages at least 100 MiB use the background queue; smaller VPKs install inside the app. |
| **Any VPK** | All confirmed VPK installations use the background queue. |
| **Disabled** | Ordinary VPKs use foreground installation. |

Local installation does **not** require Wi-Fi or an HTTP download. The resident worker captures the source, extracts the package, promotes the prepared application and persists its result. Queueing a task and completing its installation are separate stages.

### Updating File Manager from File Manager

1. Open the replacement File Manager VPK and confirm the displayed version/build comparison.
2. The app prepares and publishes its background task, then closes so its executable can be replaced.
3. The resident worker waits for the required context, completes installation and records the result.
4. On the next launch, File Manager checks the installed build against the update receipt.

**Self-update always uses the background path**, even when the ordinary-package policy is disabled. Closing the app alone is not proof that an update succeeded.

For batches, **Install All** prepares/publishes the selected packages and distinguishes completed foreground installs from tasks merely queued for the service. An active task owns its staging data; another request must not overwrite it. Native progress, cancellation and the final result need to be checked independently.

### Activity and troubleshooting

The published source includes module/queue diagnostics. Newer test builds are moving this area toward **Downloads and Installations** activity/history. Labels and capabilities therefore vary by build.

| Path | What it helps diagnose |
| --- | --- |
| `ux0:data/FileManager/bginstall.log` | Service startup, preparation, extraction and package promotion |
| `ux0:data/FileManager/install-diagnostic.log` | Published module/queue diagnostic checks |
| `ux0:data/FileManager/lifecycle.log` | Foreground/background, power and memory events, when enabled |
| `ux0:data/FileManager/crop.log` | Crop failures in newer test builds |

Some current test builds still have missing installation-task icons or completion notifications that do not open the target app. A successful promotion and a correct notification are different results. See [known limitations](#validation-and-known-limitations) and the [bug-report guide](CONTRIBUTING.md#reporting-a-bug).

Developers can read the [background installation/self-update integration guide](https://github.com/WolffsRoom/FileManager/blob/test/docs/integracao-instalacao-livearea.md) for queue ownership, recovery, source validation and adapting the workflow to another project.

## LiveAreaPlus

[**LiveAreaPlus**](https://github.com/WolffsRoom/LiveAreaPlus) is the companion project for shared resident services and optional per-app LiveArea integration. Its longer-term scope includes replacing overlapping legacy components with a common implementation, while letting each participating app describe its own update source and optional search link.

| Integration | Current distinction |
| --- | --- |
| **Local background VPK installation** | Implemented in File Manager's development line; supplied builds must use a matching service revision. |
| **Shared background downloads** | Active companion-project development with paired producers and service binaries; not every File Manager URL download uses this path. |
| **Native LiveArea update discovery/button** | Still under development; not complete or validated end to end. |
| **Optional magnifier/search customization** | Independent of installation and update support; not required for local installs. |

The local installer, a native-looking progress notification and a real native HTTP download task are different mechanisms. The current project should not be treated as a finished replacement for every Download Enabler, FMLiveArea or VitaHomebrewUpdate feature.

See the [architecture guide](docs/architecture.md#background-installation-and-liveareaplus) for the app/service boundary and the companion repository for its current protocol.

## Screenshots

These images document earlier development layouts. Current test builds include additional features and may look different.

<p align="center">
  <img src="Release/Screenshots/Main%20menu.png" alt="Storage overview" width="49%">
  <img src="Release/Screenshots/Other%20folders%20in%20Main.png" alt="Main menu shortcuts" width="49%">
</p>

<p align="center">
  <img src="Release/Screenshots/Functions.png" alt="File operations" width="49%">
  <img src="Release/Screenshots/Themes.png" alt="Theme settings" width="49%">
</p>

<p align="center">
  <img src="Release/Screenshots/Search.png" alt="Folder search" width="49%">
  <img src="Release/Screenshots/Preview%20txt.png" alt="Text preview" width="49%">
</p>

<p align="center">
  <img src="Release/Screenshots/FTP.png" alt="FTP interface" width="49%">
  <img src="Release/Screenshots/VPK%20Instalation.png" alt="VPK installation" width="49%">
</p>

<p align="center">
  <img src="Release/Screenshots/LiveArea.png" alt="File Manager LiveArea" width="70%">
</p>

<h2 align="center">Controls</h2>

<table align="center">
  <thead><tr><th align="center">Control</th><th align="left">Browser action</th></tr></thead>
  <tbody>
    <tr><td align="center"><kbd>Cross</kbd> / touch</td><td>Open the focused item</td></tr>
    <tr><td align="center"><kbd>Circle</kbd> / lower-left button</td><td>Go back</td></tr>
    <tr><td align="center"><kbd>Triangle</kbd></td><td>Open context actions for the focused item</td></tr>
    <tr><td align="center">Lower-right <code>…</code></td><td>Folder actions, connections, sorting and settings</td></tr>
    <tr><td align="center"><kbd>Square</kbd> / hold touch</td><td>Mark or unmark an item</td></tr>
    <tr><td align="center"><kbd>Start</kbd></td><td>Search the current folder</td></tr>
    <tr><td align="center"><kbd>Select</kbd></td><td>Configured FTP, QR or USB action</td></tr>
    <tr><td align="center">D-pad / analog stick</td><td>Navigate the list or individual gallery cells</td></tr>
    <tr><td align="center"><kbd>L</kbd> / <kbd>R</kbd></td><td>First/last item; previous/next file in supported previews</td></tr>
  </tbody>
</table>

<p align="center"><em>Shortcuts can vary by screen and development build.</em></p>

## Building from source

Use Docker with its Linux engine running and a POSIX shell. The supplied script uses the standard hard-float `vitasdk/vitasdk:latest` environment and Python 3:

```sh
git clone --branch test https://github.com/WolffsRoom/FileManager.git
cd FileManager
sh scripts/build.sh Release v1.06-test
```

The VPK is written to **`build/FileManager.vpk`**. A timestamped copy is preserved under `scripts/build/vpk/v1.06-test/`; the label does not publish a release or change the application's version.

For a direct build inside a VitaSDK environment:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8
```

The build includes the project's RCO compiler, pinned HTTPS dependency prefix and vendored media/metadata components. ScePaf's hard-float ABI, `-mword-relocations` and the module-gap linker script are part of the configuration. No Sony RCO compiler is required.

In the published source, `FM_NATIVE_PROFILE=ON` uses an **80 MiB total budget**, including a **16 MiB physical subset**. `FM_NATIVE_MEMORY_KIB`, `FM_NATIVE_PHY_KIB` and the experimental `FM_SHARED_DATA_SERVICE` option are documented in the [build guide](docs/building.md). Supplied diagnostic VPKs may use different paired configurations.

`tests/` contains compiled host fixtures, source/resource checks and media test support. Run targeted checks for the changed feature, compile the ARM application and validate package identity/resources/module pairing before hardware testing. See [building and validation](docs/building.md#validation) for examples and dependencies.

## Repository structure

```text
src/                    ScePaf browser, settings, lifecycle and previews
  core/                 Filesystem, archives, packages, metadata and queues
modules/                Resident installer, protected-content bridges and USB
resource/               Interface XML, locales, icons and packaged themes
paf/                    ScePaf headers, imports and wrappers
third_party/            Dependencies, licenses and companion helpers
legacy/                 Reused FMVita/VitaShell components and references
tools/                  RCO compiler, packaging and dependency utilities
tests/                  Host regressions, fixtures and test support
docs/                   User/developer guides and dated development notes
Release/                Project branding and historical screenshots
```

The [architecture guide](docs/architecture.md) links each area to the development source and explains which tasks belong to the app versus the resident worker. Existing dated notes remain available for investigation history; a design plan is not proof of a shipped capability.

## Development history

- **v1.06:** native-profile work, local/background and self-update installation, configurable routing, gallery/media improvements, audio metadata/artwork, Vinyl view, customization and interface density. Newer test builds extend text editing, cropping and template previews.
- **v1.0–1.05:** file operations, selection, preview/player behavior, installation and LiveArea integration iterations.
- **v0.8–0.9:** animated GIFs, media export, archive operations, app-folder installation, QR downloads and MP4 preview work.
- **v0.1–0.7:** initial ScePaf interface, browser, basic operations, themes and media-preview foundations.

These are development milestones, not a list of currently available public releases. Full testing notes and the distinction between source and supplied VPKs are in [project status](docs/status.md).

## Validation and known limitations

File Manager is being tested on real PS Vita hardware, with ongoing reports and fixes from the Wolff's Room community. Recent work includes ARM builds, VPK integrity/identity checks, queue and archive regressions, image processing and XML parsing tests. Results apply to the particular revision tested.

- **Native coexistence:** memory-extended homebrews, other native apps and plugin combinations can expose resource or lifecycle conflicts.
- **FTP sleep/resume:** C1-3490-6 has been reported after screen-off/sleep with FTP active; the root cause and a complete fix are not yet confirmed.
- **Installation:** notification icons, completion shortcuts and resident-version compatibility remain active integration work.
- **Media and editing:** video timing/codecs, large GIFs/images, recent crop/editor changes and touch behavior need broader device coverage.
- **USB/PFS:** storage devices and protected-content operations must be validated against the actual console setup.

Vita3K does not execute this ScePaf interface. `tools/ui_viewer/` is a simulated layout viewer, useful for some layout work but not a substitute for testing native input, audio, dialogs, services or suspension.

To help, [report an issue](CONTRIBUTING.md#reporting-a-bug) with the exact VPK/build, firmware, reproduction steps and relevant logs. [Current status](docs/status.md) keeps unfinished integrations separate from implemented features.

## Credits

File Manager is possible because of the following developers, libraries, applications and reference repositories:

### Foundations and implementation references

- **[TheFloW](https://github.com/TheOfficialFloW)** and VitaShell contributors - original [VitaShell](https://github.com/TheOfficialFloW/VitaShell) file-manager code, VPK workflow and system modules.
- **[WolffsRoom](https://github.com/WolffsRoom)** - [FMVita](https://github.com/WolffsRoom/FMVita), the File Manager redesign, integration and development.
- **[GrapheneCt](https://github.com/GrapheneCt)** - [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE), [NetStream](https://github.com/GrapheneCt/NetStream), EMPVA and the core ScePaf research/reference implementation used by this project.
- **[Muhammad Ibrahim / Ibrahim778](https://github.com/Ibrahim778)** - [Better Homebrew Browser](https://github.com/Ibrahim778/BetterHomebrewBrowser), used as an additional ScePaf implementation reference.
- **[ing156](https://github.com/ing156)** - [VitaPlane](https://github.com/ing156/VitaPlane), used as an interface and behavior reference; no VitaPlane UI code is included.
- **Files prototype** - the earlier local ScePaf file-manager prototype that supplied the initial LiveArea workflow and was used to validate the new architecture.

### Libraries and toolchain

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

### Assets, validation and development support

- **[Vita3K contributors](https://github.com/Vita3K/Vita3K)** - firmware/resource inspection and validation environment. Vita3K does not run the ScePaf application itself.
- **[Icons8](https://icons8.com/)** - source of interface icons adapted from the Liquid Glass icon family.
- **Google Gemini** and **Anthropic Claude** - development support for debugging, analysis, prototyping and implementation.
- **OpenAI Codex** - development support, repository review and release preparation.



### Recent test-build work

The following references also support newer locally tested work; see [project status](docs/status.md) for the distinction from published source:

- **[libjpeg-turbo contributors](https://libjpeg-turbo.org/)** — JPEG decoding used by the newer crop implementation; upstream notices are retained with that implementation.
- **[robin994 / LiveAreaDesigner](https://github.com/robin994/LiveAreaDesigner)** — numeric firmware-layout metadata used by the static template preview. Firmware RCO resources are not redistributed with the preview.
- **[Wolff's Room / LiveAreaPlus](https://github.com/WolffsRoom/LiveAreaPlus)** — companion shared-service development. Native update discovery, remote downloads and local installation have separate implementation and validation requirements.

Thanks to the members of the **Wolff's Room Discord** who helped test features, reproduce bugs and check behavior on real hardware.

## License

File Manager is licensed under [GNU GPL-3.0](LICENSE). Third-party components retain their own licenses and notices in their respective directories.

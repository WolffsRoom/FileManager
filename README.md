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

**File Manager** brings file management, media previews and customization together in an interface built around the Vita's native widgets, sounds and transitions. It continues the work of [FMVita](https://github.com/WolffsRoom/FMVita), Wolff's Room's fork of [VitaShell](https://github.com/TheOfficialFloW/VitaShell), with a new **ScePaf** interface and its own Title ID: `FILEMGR01`.

**Development is on [`test`](https://github.com/WolffsRoom/FileManager/tree/test).** The default branch retains an earlier implementation; this page introduces the current development work. Test builds and source snapshots are not a finished public release. See [project status](docs/status.md) for what is implemented, under test or still planned.

<p align="center">
  <a href="docs/README.md">Documentation</a> ·
  <a href="docs/user-guide.md">User guide</a> ·
  <a href="docs/building.md">Build from source</a> ·
  <a href="docs/architecture.md">Architecture</a> ·
  <a href="CONTRIBUTING.md">Contribute</a> ·
  <a href="docs/credits.md">Credits</a>
</p>

## Features

| Area | What it includes |
| --- | --- |
| **Files and folders** | Copy, move, paste/cancel, rename, delete, new folders, multiple selection, search, sorting, folder favorites and recent items. |
| **Tools** | SHA-1 calculation, SFO inspection, text editing, hexadecimal/crash-dump viewing, protected-folder mounting and USB storage options. |
| **Images and video** | Image/GIF previews, zoom and pan, image-folder gallery and MP4 playback through SceAvPlayer. |
| **Music** | MP3, OGG and AT9 playback; Cover/Vinyl views, waveform, minimized player, supported metadata editing and MP3 artwork merging. |
| **Archives** | ZIP, 7z and VPK creation; browsing/extraction of supported ZIP, VPK, RAR, 7z, TAR and compressed-stream formats. RAR is extraction-only. |
| **Packages** | VPK identity/version preview, optional app-title editing, batch installation, background installation and File Manager self-update. |
| **Connectivity** | FTP activity/progress, rear-camera QR scanning, URL downloads and media export to the Vita's libraries. |
| **Customization** | Themes, background slideshows, interface density, menu opacity, thumbnail options, and custom app icon/LiveArea assets. |

Features are at different stages of hardware testing. Image cropping, the expanded text editor and `template.xml` preview are newer test-build work; they are not yet included in the published `test` source snapshot. [Status and limitations →](docs/status.md)

## Getting started

Install a VPK supplied for testing with VitaShell or another compatible installer, then launch **File Manager**. Development has focused on **PS Vita firmware 3.65 with HENkaku/taiHEN**; other firmware versions require validation.

The VPK bundles the service needed for its local background installer. That path does not require Download Enabler or VitaHomebrewUpdate. A new resident-service revision can require one reboot; an ordinary app-only update does not automatically require one.

**Background installation is different from the native LiveArea update button.** [LiveAreaPlus](https://github.com/WolffsRoom/LiveAreaPlus) is the companion project for shared background services and ongoing native-update integration. The updater and browser-download replacement are not being advertised as finished features.

[Installation, themes and everyday use](docs/user-guide.md) · [Background-installation integration](docs/architecture.md#background-installation-and-liveareaplus)

## Screenshots

<p align="center">
  <img src="Release/Screenshots/Main%20menu.png" alt="File Manager storage overview" width="49%">
  <img src="Release/Screenshots/Functions.png" alt="File Manager file operations" width="49%">
</p>

<p align="center"><em>Earlier development layouts; current test builds may look different.</em></p>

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

## Development

With Docker running, clone the development branch and use the supplied build script:

```sh
git clone --branch test https://github.com/WolffsRoom/FileManager.git
cd FileManager
sh scripts/build.sh Release v1.06-test
```

Output: `build/FileManager.vpk`. The script also keeps a timestamped copy under `scripts/build/vpk/`. See the [build guide](docs/building.md) for requirements, options and tests, and the [repository map](docs/architecture.md#repository-map) for where each component lives.

The native profile supports background coexistence, with resource limits. Media compatibility, extended-memory homebrews, FTP sleep/resume and installation notifications still require testing on real hardware. [Report an issue](CONTRIBUTING.md#reporting-a-bug) with the build, steps and relevant logs.

## Credits and license

Built on the work of **TheFloW and VitaShell contributors**, **GrapheneCt**, **Ibrahim778**, **VitaSDK contributors**, and the libraries and developers listed in the [full credits](docs/credits.md). Thanks to the **Wolff's Room Discord** community for testing and feedback.

File Manager is licensed under [GPL-3.0](LICENSE). Third-party components retain their own licenses and notices.

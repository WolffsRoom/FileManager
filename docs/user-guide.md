# User guide

These instructions refer to development builds from the `test` line. Screen labels and available actions can change between builds. See [status](status.md) before comparing a supplied VPK with the public source.

## Install and update

1. Obtain a VPK supplied for testing, or [build the development source](building.md).
2. Transfer it by USB or FTP and install with VitaShell or another compatible installer.
3. Open **File Manager** from LiveArea. Its Title ID is `FILEMGR01`, separate from FMVita and VitaShell.

Firmware **3.65 with HENkaku/taiHEN** is the primary test environment. The VPK includes the modules needed by its own installation workflow; installing unrelated legacy download/update plugins is not a prerequisite for local VPK installation.

File Manager can install its own VPK update. It compares package identity, app version and build information to distinguish an update, downgrade or reinstall. Self-update publishes a background task and closes the app so its executable can be replaced. The next launch checks the update receipt; closing alone does not prove success.

A changed resident service may need a reboot to load its new code. Keep the VPK and service revisions paired. If an older build blocks its own updater, install the replacement through VitaShell.

## Files and folders

Use **Triangle** for the focused item's actions and the lower-right **…** menu for folder-level actions. Use **Square** or hold touch to mark items. Copy/move keeps a pending clipboard operation until paste or cancel; folder favorites are separate from selection.

The browser supports search, sorting, file details, recent items, SHA-1 and SFO inspection. Available actions depend on the item: an installed directory under `ux0:app` is not an ordinary folder-install target. Protected folders may require PFS mounting and appropriate permissions.

ZIP and VPK are related containers, but an arbitrary ZIP renamed `.vpk` is not an installable app. Archive creation supports ZIP, 7z and VPK; RAR support is for browsing/extraction only.

## Media and text

Image previews support zoom, pan and full-screen viewing. Image-only folders can use gallery navigation. The audio player supports MP3, OGG and AT9, cover artwork, a minimized player, Cover/Vinyl views and supported metadata editing. Selecting one square image with MP3 files offers artwork merging.

Video uses SceAvPlayer: an `.mp4` extension alone does not guarantee compatible codecs, audio or playback performance. GIFs, large images and unsupported encodings can also hit the native memory budget.

The published text editor is line-based. Newer supplied test VPKs also include expanded line selection/copy/paste, image cropping and a static `template.xml` preview. Those additions have not yet been published in the current `test` source snapshot.

## Background installation

**Settings → Install VPK in LiveArea** controls ordinary packages:

| Policy | Result |
| --- | --- |
| Only from 100 MB | Default: packages at least 100 MiB use the background queue. |
| Any VPK | Confirmed packages use the background queue regardless of size. |
| Disabled | Ordinary packages install inside File Manager. |

Self-updates always use the background path. Local installation needs no Wi-Fi. Queueing is not the same as completion, and a visible progress notification is not proof of a native HTTP download. Some builds still have missing task icons or broken completion shortcuts; check the actual install result and [known issues](status.md).

## Themes and useful paths

Interface settings control density, text size, menu opacity and optional thumbnails. Color themes can be combined with image backgrounds. Custom app-icon/LiveArea themes generate a replacement VPK for installation rather than overwriting the running app.

| Path | Purpose |
| --- | --- |
| `ux0:Downloads/` | Downloaded files and VPKs transferred for testing. |
| `ux0:data/FileManager/config.txt` | Application preferences. |
| `ux0:data/FileManager/background/` | Custom background images and slideshows. |
| `ux0:data/FileManager/themes/Custom/` | Custom `icon0.png`, `bg0.png`, `pic0.png` and `startup.png`. |
| `ux0:data/FileManager/bginstall.log` | Installation phases and service results. |
| `ux0:data/FileManager/lifecycle.log` | App foreground/background and resource diagnostics, when enabled. |

Custom asset sizes are **128×128** (`icon0`), **840×500** (`bg0`), **960×544** (`pic0`) and **280×158** (`startup`). Keep original artwork; firmware-compatible PNG conversion is handled by the asset-theme workflow. Transfer/activity reporting in FTP is independent from the background installer.

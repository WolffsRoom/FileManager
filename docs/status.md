# Project status

Updated December 14, 2026. File Manager **v1.06 is in development**. Version labels identify source/test snapshots, not a promise of a public release.

## Which version does this repository describe?

| Location | Meaning |
| --- | --- |
| Default `master` branch | Earlier application implementation, with the current project overview and guides. |
| [`test` branch](https://github.com/WolffsRoom/FileManager/tree/test) | Published v1.06 development source. |
| VPKs supplied directly for testing | May include newer local changes and a different paired service. Check the package's build identity. |

The documentation update does not create a release, publish a VPK or merge experimental application changes into the default branch.

## Implemented development features

The published development source contains the native browser, file operations, archive tools, media previews, audio metadata/artwork handling, customization, local/background VPK installation and self-update. These features have different levels of real-hardware coverage; see the [feature overview](../README.md#features) and [build guide](building.md#validation).

## Newer test-build work

- Expanded line-based text editing, copy/paste and multi-line selection.
- Image cropping, asset-size presets and static `template.xml` preview.
- Downloads/installations activity presentation.
- FTP sleep/resume, large-ZIP seeking and selection/preview corrections.
- A paired shared-service implementation developed with LiveAreaPlus.

These newer changes are not all present in the published `test` source. Some are awaiting hardware retests or further integration. A successful local test is not evidence that a corresponding public build exists.

## Known limitations and current priorities

| Area | Current boundary |
| --- | --- |
| Native LiveArea updater | Not complete or validated end to end; separate from local background installation. |
| Installation notifications | Some test builds lack the target icon or fail to open the installed app from the completion notice. Successful promotion and a correct notification are separate checks. |
| FTP and sleep | C1-3490-6 has been reported after screen-off/sleep with FTP active. Logs are preserved; the root cause and a complete fix are not confirmed. |
| Native coexistence | Firmware 3.65 is the primary test target. Native mode does not guarantee coexistence with extended-memory homebrews or every plugin combination. |
| MP4/GIF/images | Supported containers do not guarantee compatible codecs, timing or enough memory for every file. |
| Editor/gallery/crop | Recent UI corrections require validation on Vita. Static template preview is not the complete Shell renderer. |
| USB/protected folders | Device selection, PFS access and system-facing operations need testing with the user's actual setup. |

LiveAreaPlus aims to consolidate background services and optional per-app LiveArea customization. File Manager's local install path does not require the three legacy download/update plugins; this does not establish that the companion project already replaces every legacy feature.

## What has been checked?

Recent development work includes ARM compilation, VPK identity/resource/module checks and targeted host tests for queues, archives, image processing and XML parsing. These checks apply to their particular source/package revisions. Audio smoothness, touch behavior, native notifications and suspension must still be checked on actual hardware.

For bugs, include the exact build, firmware, operation and relevant logs using the [reporting guide](../CONTRIBUTING.md#reporting-a-bug). Older dated notes in `docs/` preserve investigation history and may describe superseded behavior.

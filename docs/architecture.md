# Architecture

File Manager has a ScePaf application, portable file/media helpers and resident system-facing modules. Source links below point to the development [`test` branch](https://github.com/WolffsRoom/FileManager/tree/test).

## Repository map

| Location | Responsibility |
| --- | --- |
| [`src/`](https://github.com/WolffsRoom/FileManager/tree/test/src) | Browser, settings, previews, input and application lifecycle. |
| [`src/core/`](https://github.com/WolffsRoom/FileManager/tree/test/src/core) | Filesystem operations, archives, package identity, metadata and queue contracts. |
| [`modules/bginstaller/`](https://github.com/WolffsRoom/FileManager/tree/test/modules/bginstaller) | Published local resident installer, ZIP extraction, promotion and progress. |
| [`modules/`](https://github.com/WolffsRoom/FileManager/tree/test/modules) | Protected-content bridges, USB and older LiveArea integration experiments. |
| [`resource/`](https://github.com/WolffsRoom/FileManager/tree/test/resource) | Interface XML, locales, icons, media and packaged theme assets. |
| [`paf/`](https://github.com/WolffsRoom/FileManager/tree/test/paf) | ScePaf headers, import descriptions and wrappers. |
| [`third_party/`](https://github.com/WolffsRoom/FileManager/tree/test/third_party) | Dependencies, upstream notices and portable companion helpers. |
| [`legacy/`](https://github.com/WolffsRoom/FileManager/tree/test/legacy) | Reused FMVita/VitaShell components and earlier implementation references. |
| [`tools/`](https://github.com/WolffsRoom/FileManager/tree/test/tools) | RCO compilation, packaging, dependency and layout tools. |
| [`tests/`](https://github.com/WolffsRoom/FileManager/tree/test/tests) | Host regressions, fixtures and hardware-test support. |
| [`docs/`](README.md) | User/developer guides and dated development notes. |

Folder names such as `assets/`, `resource/` and `Release/` reflect different stages of the project. Runtime packaging is defined by [CMakeLists.txt](https://github.com/WolffsRoom/FileManager/blob/test/CMakeLists.txt); screenshots and branding are not installed merely because they exist in the repository.

## Application and lifecycle

The ScePaf layer owns pages, lists, dialogs and input. Jobs perform file/media work away from UI callbacks; completion returns through the app's UI lifecycle. Closing a page must not leave callbacks referencing destroyed widgets.

The native profile permits coexistence with other applications within the configured resource budget. File Manager's foreground-sensitive FTP and media functions are intended to pause when it leaves the foreground and resume on return. This differs from a resident worker continuing a published installation after the app exits. Sleep/resume and low-memory coexistence remain active validation areas.

## Background installation and LiveAreaPlus

```mermaid
flowchart LR
    A[File Manager] -->|Validate and publish| Q[Persistent task queue]
    Q --> W[Resident worker in SceShell]
    W --> E[Capture source and extract]
    E --> P[Promote prepared application]
    W --> N[Native progress notification]
    W --> R[Persist result]
    R -->|Next launch| A
```

The worker's lifetime is separate from the app process. File Manager can close for self-update while the worker waits, installs the prepared package and records the result. The next launch verifies the receipt against the installed build.

Three operations must stay distinct:

1. **Local VPK installation:** a local source, durable queue and package promotion; no Wi-Fi is required.
2. **Remote downloads:** HTTP transfer, validation, cancellation and recovery; an app-owned download does not survive process exit by itself.
3. **Native update discovery:** the LiveArea update button detecting/offering a new package; this requires additional integration.

The published snapshot bundles `module/bginstaller_v9.suprx`. Newer paired test builds use the evolving shared service from [LiveAreaPlus](https://github.com/WolffsRoom/LiveAreaPlus). They are different service revisions, not interchangeable filenames. Matching protocol, readiness tag and binary pairing matter; do not start multiple competing consumers or reload an in-use callback.

For another developer, start with the [local-installation integration guide](https://github.com/WolffsRoom/FileManager/blob/test/docs/integracao-instalacao-livearea.md) and the companion repository. Adapt title identity, queue ownership, source validation, self-update receipts and lifecycle handling. Do not treat a visible notification as proof of a native download task, or present proposed capabilities as a finished SDK.

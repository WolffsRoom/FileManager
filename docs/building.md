# Building from source

Build the [`test` branch](https://github.com/WolffsRoom/FileManager/tree/test) for the published v1.06 development source. The default branch is an older implementation. Newer privately supplied VPKs can contain changes not yet published here.

## Requirements

- Git and Docker with the Linux engine running.
- A POSIX shell; Git Bash or WSL is suitable on Windows.
- The standard hard-float `vitasdk/vitasdk:latest` image and Python 3 inside the build environment.

The source includes the pinned HTTPS dependency prefix, rebuild sources/notices and vendored audio/metadata components. See the [HTTPS dependency guide](https://github.com/WolffsRoom/FileManager/blob/test/third_party/curl-mbedtls/README.md) before rebuilding those libraries. The Docker image tag itself is rolling; record the image digest for a reproducible build.

## Build a VPK

```sh
git clone --branch test https://github.com/WolffsRoom/FileManager.git
cd FileManager
sh scripts/build.sh Release v1.06-test
```

The script runs CMake in Docker, produces `build/FileManager.vpk` and preserves a timestamped copy in `scripts/build/vpk/v1.06-test/`. The label is an archive name; it does not create a Git tag or change the app version.

Inside an existing VitaSDK environment, the equivalent direct build is:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j8
```

The hard-float ScePaf ABI, `-mword-relocations` and module-gap linker script are required build details, not optional optimizations. `tools/rcoc.py` builds the interface resources; no Sony RCO compiler is needed.

## Relevant options

| CMake option | Published `test` default | Purpose |
| --- | --- | --- |
| `FM_NATIVE_PROFILE` | `ON` | Native application profile and lifecycle behavior. |
| `FM_NATIVE_MEMORY_KIB` | `0x14000` | Total native memory budget: 80 MiB, including the physical subset. |
| `FM_NATIVE_PHY_KIB` | `0x4000` | Physical subset: 16 MiB. |
| `FM_SHARED_DATA_SERVICE` | `OFF` | Experimental paired LiveAreaPlus source integration. |

Native budgets and experimental shared-service options need hardware testing. These defaults describe the checked-in source, not every supplied diagnostic VPK. Do not copy a build cache from another service revision or silently mix resident binaries.

## Validation

Tests live under [`tests/`](https://github.com/WolffsRoom/FileManager/tree/test/tests). The suite contains compiled host fixtures, resource checks and source-level regression checks; they do not all provide the same evidence.

- `tests/queue_history.ps1` compiles the real queue guard against a historical-directory fixture; it requires PowerShell and MSVC Build Tools on Windows.
- `tests/archive_formats.py` exercises archive behavior with a host executable; read its arguments and dependencies before running.
- `tests/audio_tags_host/` covers the separate host metadata target.
- `tests/native_media/` contains native-profile/media fixtures and notes.

For a changed feature, run its targeted checks, compile the ARM application and validate the VPK's identity, resources and module pairing. Then test the behavior on Vita. A source-pattern check or successful build does not validate audio timing, touch routing, suspension or SceShell hooks.

`tools/ui_viewer/` is a simulated layout viewer. Vita3K does not currently execute this ScePaf interface; neither replaces real-hardware validation.

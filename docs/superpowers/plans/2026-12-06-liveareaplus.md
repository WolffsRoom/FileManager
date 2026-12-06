# LiveAreaPlus Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. The user chose inline execution in this conversation. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build one independently distributed LiveAreaPlus Shell plugin and its File Manager installer/settings integration.

**Architecture:** Portable C handles profiles, releases, job state and migration policy; typed C++ Vita adapters own native UI and a single set of shared download hooks. One background service handles title-scoped update jobs, leaving Shell UI callbacks short. File Manager is the configuration/installation client, not a required running update host.

**Tech Stack:** C11/C++11, VitaSDK/taiHEN, verified ScePaf interfaces, licensed BearSSL/PKGj/miniz components as needed, CMake host and ARM builds.

**Spec:** `docs/superpowers/specs/2026-12-06-liveareaplus-design.md` (approved by the user on 2026-12-06).

## Global Constraints

- Publish plugin source at `WolffsRoom/LiveAreaPlus`; initial validated firmware target is retail 3.65.
- Per-app `sce_sys/liveareaplus.ini`, schema 1; standard SFO identity/version; legacy `homebrew_update.ini` fallback only when the new profile is absent.
- Configured sources are independent HTTPS manifests, full replacement VPKs only, exact title/version/size/digest validation.
- Download permission is distinct from install/target-close permission; durable confirmed jobs may resume only their authorized operation.
- User overrides live in `ux0:data/LiveAreaPlus/overrides/<TITLE_ID>.ini`.
- One owner of shared download patches; no coexistence with active legacy replacements, no UI-thread network/decompression, no claimed completion without installed-file verification.
- GPL/BSD/MIT notices retained; do not copy the unlicensed VitaHomebrewUpdate service implementation or redistribute its binary.
- PS Store hiding and extra native buttons remain capability-gated research; their absence cannot break core features.
- Keep original local VPKs and unrelated plugin directives; native update cache is independently owned.

## Review Focus

1. Two apps with the same display name must never exchange search destinations or update jobs.
2. A failed/overlapping refresh must not discard the last valid release or report the installed app current.
3. Reboot after download consent must not silently become install/target-close consent.
4. A partially edited boot config or still-resident legacy module must not activate duplicate hooks.
5. Large/many-file packages must keep UI responsive, report foreground waits separately and preserve the installed app on failure.

## Workspaces and ownership

Use isolated checkouts under `C:\Users\wolff\.codex\worktrees\liveareaplus\`:
`LiveAreaPlus` for the new empty repository and `FileManager` for a linked worktree
on `feat/liveareaplus`. Attach both to the chat. Preserve the original File Manager
`test` checkout and its untracked device logs/assets.

Native plugin paths below are relative to the LiveAreaPlus repository. File
Manager changes explicitly use the `FileManager/` prefix. Copy the approved spec
and this plan into the plugin repository so source/build documentation travels.

### Task 1: Versioned profiles and independent-source contract

**Files:** `CMakeLists.txt`, `include/liveareaplus/profile.h`, `src/core/profile.c`, `tests/profile_test.c`, `examples/app-one/sce_sys/liveareaplus.ini`, `examples/app-two/sce_sys/liveareaplus.ini`, `LICENSE`, `THIRD_PARTY.md`.

**Interfaces:** Define fixed-capacity `LpIdentity`, `LpProfile` and `LpResult`; export
`lp_profile_parse(const char *, size_t, const LpIdentity *, LpProfile *)`,
`lp_profile_parse_legacy(...)`, and
`lp_profile_override(const char *, size_t, const LpIdentity *, const LpProfile *, LpProfile *)`.
Identity fields include title ID, APP_VER, content ID and display titles; feature
flags describe optional search/update/store requests without asserting support.

- [ ] Write failing host tests for schema 1, nine-character identity matching, missing versus invalid profiles, UTF-8/length bounds, duplicate keys, unsupported major schema, HTTPS URLs and partial override precedence.
- [ ] Run `cmake -S . -B build/host -DLP_HOST_TESTS=ON`, build, then `ctest --test-dir build/host --output-on-failure`; verify the intended missing implementation failures.
- [ ] Implement bounded parsers and the absent-only legacy fallback. Add two example profiles with distinct sources; document every v1 key and source/license boundaries.
- [ ] Run host tests to green and commit `feat: define per-app LiveAreaPlus profiles`.

### Task 2: Manifest identity, version and published snapshot

**Files:** `include/liveareaplus/release.h`, `src/core/release.c`, `src/core/search.c`, `tests/release_test.c`, `tests/search_test.c`.

**Interfaces:** Define `LpRelease`, `LpReleaseCache` and a three-way numeric version
comparison. Export `lp_release_parse(const char *, size_t, const LpIdentity *, LpRelease *)`,
`lp_release_publish(LpReleaseCache *, const LpRelease *, int check_result)` and
`lp_search_resolve(const LpProfile *, const LpIdentity *, size_t count, const char *uri, char *, size_t)`.
Use immutable validated snapshots; failed checks preserve the prior valid entry.

- [ ] Write failing tests for foreign IDs, invalid native versions, digest/size/URL bounds, cross-host HTTPS, XML escaping, stale/failed refresh and duplicate display-name search ambiguity.
- [ ] Run the release/search tests and observe intended failures.
- [ ] Implement native titlepatch VPK parsing and exact/unambiguous title routing; an error is never mapped to an up-to-date verdict.
- [ ] Run all host tests and commit `feat: validate releases and isolate per-title search`.

### Task 3: Durable jobs, consent and task ownership

**Files:** `include/liveareaplus/job.h`, `src/core/job.c`, `src/core/job_store.c`, `tests/job_test.c`, `tests/recovery_test.c`.

**Interfaces:** Define `LpJob`, `LpJobEvent`, `LpJobEvidence`, `LpJobIo` and
`lp_job_step(LpJob *, LpJobEvent, const LpJobEvidence *)`;
`lp_job_save/load` use injected atomic file operations. A job binds title,
version, digest, size and consent, not mutable global latest-release state.

- [ ] Write failing tests for download-only consent, target-close consent, interrupted confirmed installation, failed staging, partial atomic save and concurrent different-title jobs.
- [ ] Include adversarial foreign native task IDs/tokens and the existing File Manager `fm-<token>.vpk` namespace: another service must remain its sole consumer.
- [ ] Implement transitions and restart recovery using only verified evidence; preserve prior installed files on stage failure.
- [ ] Run all host tests and commit `feat: add recoverable update job lifecycle`.

### Task 4: Shared hook ownership and independent plugin runtime

**Files:** `src/vita/main.cpp`, `src/vita/firmware.cpp`, `src/vita/search_bridge.cpp`, `src/vita/browser_download.cpp`, `src/core/patches.c`, `include/liveareaplus/status.h`, `exports.yml`, `tests/patches_test.c`, `tests/download_dispatch_test.c`, `scripts/build.ps1`.

**Interfaces:** `LpHookOps` injects hook/install/release operations for host tests;
`lp_hooks_activate(const LpFirmware *, const LpHookOps *, LpStatus *)` reports
per-feature setup/capability state. Export one Shell module `LiveAreaPlus`.
Discovery reads installed SFO/profile data and reloads individual changed titles.

- [ ] Write failing tests proving shared HEAD/GET and export points are installed once, partial setup rolls back, unsupported NIDs fail closed and known foreign tasks pass through.
- [ ] Implement the 3.65 adapter using permitted Download Enabler behavior/source with attribution, existing working search routing and guarded native imports.
- [ ] Add native module conflict detection without assuming a file on disk is resident. Keep network and scans out of import callbacks.
- [ ] Build the ARM `.suprx`, run host tests and commit `feat: unify native search and browser download hooks`.

### Task 5: Native update UI and verified installation pipeline

**Files:** `src/vita/update_controller.cpp`, `src/vita/update_ui.cpp`, `src/vita/transfer.cpp`, `src/vita/installer.cpp`, `src/core/zip.c`, `include/liveareaplus/platform.h`, `tests/transfer_test.c`, `tests/installer_test.c`, `tests/ui_lifecycle_test.cpp`, licensed `third_party/` sources/notices.

**Interfaces:** `LpTransferOps`, `LpInstallerOps` and typed native UI callbacks feed
Task 3 evidence. `lp_update_request_check(title, force)` schedules checks;
native user actions create consent-bound jobs from Task 2 snapshots. Network
operations use certificate-verified HTTPS and bounded redirects/timeouts.

- [ ] Write failing tests for truncated/resumed transfers, bad hashes, ZIP traversal/CRC, metadata mismatch, short writes, cancellation and exactly-once deferred UI callbacks.
- [ ] Reuse the licensed, working ZIP/BGDL/promotion primitives with explicit ownership adaptation; do not copy the unlicensed updater service or guessed opaque PAF structs.
- [ ] Implement download/verify/extract/wait/promote phases, before-launch install decisions, final SFO/executable verification and recoverable notifications.
- [ ] Validate ABI imports/types in ARM builds and run all host tests. Commit `feat: add consent-bound native homebrew updates` only with truthful capability state.

### Task 6: File Manager migration and per-app settings

**Files:** `include/liveareaplus/client.h`, `src/vita/status_server.cpp`, `src/core/migration.c`, `tests/migration_test.c`, `FileManager/src/livearea_plus.cpp`, `FileManager/src/livearea_plus.h`, `FileManager/src/settings_menu.cpp/.h`, `FileManager/resource/file_manager_plugin.xml`, `FileManager/resource/locale/*.xml`, `FileManager/CMakeLists.txt`.

**Interfaces:** A versioned loopback-only status/reload protocol exposes installed
and active versions, per-feature support and restart pending. The migration
policy returns concrete changes for existing directives/resident modules;
apply only after File Manager's confirmation, hash verification and config CAS.

- [ ] Write failing migration tests for duplicate `*main` sections, case/path variants, concurrent edits, upload failure and resident legacy modules after an on-disk config change.
- [ ] Add the LiveAreaPlus settings page: install/update status, concrete conflict confirmation, app profile list, search/update overrides and unavailable appearance capabilities.
- [ ] Preserve unrelated directives and original plugin files; back up binary/config, atomically activate the pinned replacement and require reboot rather than hot-loading competing hooks.
- [ ] Keep File Manager's standalone VPK installation working when LiveAreaPlus is absent. Test task-consumer isolation, build both projects and commit the integration.

### Task 7: Installation timing and measured extraction improvements

**Files:** `include/liveareaplus/metrics.h`, `src/core/metrics.c`, `src/vita/installer.cpp`, `src/vita/transfer.cpp`, `tests/extraction_io_test.c`, `tests/metrics_test.c`, `tools/benchmark_report.py`, `docs/performance.md`.

**Interfaces:** `lp_metrics_phase` records monotonic phase boundaries, bytes and
entries; foreground/user wait has its own duration. Transfer/extraction callbacks
expose I/O counters without logging user files or blocking every block.

- [ ] Write failing tests for repeated directory creation, sequential redundant seeks and phase accounting across interrupted jobs; assert integrity/path checks remain enforced.
- [ ] Establish the unoptimized I/O-count baseline, then add bounded directory caching and sequential-position tracking only where measured; keep original user packages and needed staging copies.
- [ ] Compute integrity checks during existing byte passes where possible; benchmark buffer choices rather than assuming larger or parallel writes are faster.
- [ ] Run the same small, >100 MiB and many-file VPK cases on Vita, three runs/median with cache conditions recorded. Report transfer/extraction/promotion separately and do not promise an unmeasured speedup.
- [ ] Commit validated changes and measured results; retain explicit foreground-wait UI if system promotion requires it.

### Task 8: Native appearance research, release and end-to-end validation

**Files:** `docs/native-ui-research.md`, `docs/app-contract.md`, `README.md`, `.github/workflows/build.yml`, `tools/package_release.py`, `tests/release_package_test.py`, File Manager pinned plugin artifact/version metadata.

- [ ] Investigate PS Store and an additional native action using typed/scoped UI access; document verified identifiers/call context and unsupported cases. Keep these capabilities off if title-scoped control cannot be proven.
- [ ] Write failing package tests checking schema examples, correct title/version/digest, complete source/notices and exact pinned plugin bytes; build reproducibly and run all tests.
- [ ] Have an independent final reviewer inspect the whole change, license boundaries and uncovered failure cases before final integration; address findings and re-run affected checks.
- [ ] Publish plugin sources/artifacts in LiveAreaPlus and reviewed File Manager changes in `test`; verify public downloads and the installed plugin/version hashes.
- [ ] Test 3.65 cold/warm startup, native search, ordinary browser file download, one real older-to-newer VPK update, restart recovery, final installed identity and responsiveness. Hardware steps require the user; FTP alone cannot press native controls.
- [ ] Report actual supported capabilities, measured performance and any experimental UI limitations. Do not call the native updater fixed from a build/parser/setup-status result alone.

## Execution and scope notes

The user chose implementation here, without implementation subagents. The
required design builder check is complete; its questions about authorization,
payload type and source trust are resolved in the approved spec. Use test-first
cycles for the core and targeted regressions, with a final independent review.
Any new architectural requirement or unsupported essential native UI path is
reported before inventing another unsafe firmware patch. The approved optional
appearance research is not a reason to ship incomplete core update behavior.

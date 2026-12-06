# LiveAreaPlus: unified plugin and File Manager integration

Date: 2026-12-06. Status: design for review; no LiveAreaPlus binary has been built or installed.

## Intent and agreed requirements

Create an independent project at https://github.com/WolffsRoom/LiveAreaPlus.
Replace FMLiveArea with LiveAreaPlus, integrating native search customization,
browser downloads and homebrew updates in one Shell plugin. Installation and
configuration are available inside File Manager. Before migration, identify
FMLiveArea, VitaHomebrewUpdate and Download Enabler, explain the replacement,
preserve backups and activate only the unified replacement after reboot.

Applications declare compatibility in their own VPK. There is no mandatory
WolffsRoom catalog, GitHub organization or central update repository. The user
accepted a separate INI file and requested investigation of installation speed.
Investigate per-app PS Store button hiding and adding a new native action.
These UI extensions are conditional on demonstrated firmware support.

## Approaches and chosen direction

The recommended contract is a versioned `sce_sys/liveareaplus.ini` per VPK,
with identity/version in the standard SFO. A central catalog does not satisfy
the requested independence. Custom SFO fields could encode configuration, but
the INI keeps optional feature settings separate from application identity and
is easier for developers to package and extend. The user accepted the INI model.

One implementation owns shared Shell alterations. Loading the original plugins
under a renamed wrapper would retain the observed overlapping modifications.
LiveAreaPlus runs independently of File Manager; File Manager manages settings
and installation, rather than being required to remain open during updates.

## Application contract

Proposed v1 profile in each installed app's `sce_sys/liveareaplus.ini`:

```ini
[LiveAreaPlus]
schema_version=1
title_id=ABCD12345

[Search]
url=https://example.org/other-app/

[Updates]
manifest_url=https://raw.githubusercontent.com/OtherAuthor/OtherApp/main/update.xml

[LiveArea]
hide_store=1
```

`schema_version` and `title_id` identify the profile. `title_id` must match the
installed folder and standard `TITLE_ID`, with exactly nine uppercase ASCII
letters/digits. `TITLE`, localized titles, `APP_VER` and `CONTENT_ID` come from
`param.sfo`; the profile does not override installation identity or version.
Search, Updates and LiveArea sections are optional, independently enabled by
their supported entries. Missing features preserve the original behavior.

Search and manifest addresses are absolute HTTPS URLs. Profile content is data,
not executable script. Validate lengths, encodings, schemes and title identity
before using it. Reject ambiguous duplicate keys rather than relying on order.
An unsupported schema major version leaves the app on native behavior and
reports an unsupported profile to File Manager. Unknown optional keys are ignored.

The manifest initially uses the existing native `titlepatch` XML format with
available version, target title/content identity, package URL, size and SHA-1,
plus change information. It can be hosted by any developer. GitHub release tags
are not the authority for the installed Vita numeric version. Future digest or
manifest extensions require a documented version; no checksum is silently bypassed.

If the new profile is absent, support the existing flat
`sce_sys/homebrew_update.ini` fields `title_id`, `name`, `update_url`. A present
but invalid new profile does not silently activate a contradictory legacy one.
Apps without either file are unaffected.

The v1 update payload is a full replacement homebrew VPK. Native encrypted
PKGs, commercial patches and differential/incremental packages are not part of
this contract. Reject an unsupported payload rather than sending it to a VPK
installer. Legacy compatibility covers the legacy VPK update workflow.

The app's bundled HTTPS manifest, or an explicit user-selected override, is
the authority for its package URL. Cross-host HTTPS CDN redirects are allowed
with valid certificates and a bounded redirect count; HTTP downgrade is not.
Size, native SHA-1, archive checks and expected SFO identity/version remain
mandatory. A separate new publisher-key/signature system is not required in v1,
so existing compatible manifests do not need a new signing infrastructure.

## User overrides and routing

File Manager writes partial overrides to
`ux0:data/LiveAreaPlus/overrides/<TITLE_ID>.ini`, without rewriting installed
SFOs or PFS-protected app files. Effective values are profile defaults plus
explicit user overrides, still bound to that installed title. Profile changes
invalidate only that title's affected cache. Invalid addresses leave the
previous valid configuration intact and show an actionable error.

Search routing uses a verified title context when available. The existing
default-title query fallback is allowed only for a unique installed title.
When identical title names are ambiguous, preserve native search; never guess
another app's destination. Localized SFO names and URL-encoded spaces are covered.

## Unified service and installation lifecycle

The plugin exposes per-feature capabilities and meaningful state to File
Manager: absent, installed/restart pending, active, unsupported/conflicting.
Having linked hooks is not proof that an update finished or that UI is usable.
Startup must not block Shell UI, app loading or FTP while doing network work.

There is one owner for the shared download/export hooks and HEAD/GET behavior.
Detect known legacy modules/directives and unexpected altered code before
activation. Required hooks are installed transactionally, with rollback on a
partial failure. A disabled update capability must not disable a working search
feature or falsely advertise a functional installer.

Updates are title-scoped durable jobs: checking, downloading, verifying,
extracting, waiting for a permissible installation context, installing,
installed, failed or cancelled. Persist meaningful transitions atomically.
Do not clear a published valid profile snapshot while refreshing it. A failed
network check is not a report that the installed version is current.

Checks run asynchronously when the app's LiveArea opens and when the user
requests refresh; refresh forces a check instead of relying only on a cached
up-to-date decision. Other automatic checks are bounded and do not authorize
downloads. The native update control presents installed/available versions,
size and source, then asks permission to download and prepare the update.
Completion exposes a waiting-to-install action in native notifications.
Activating that action, or accepting the install prompt before app launch,
authorizes promotion of that specific title/version/digest. If the target is
running, ask before closing it. Declining keeps the old app usable.
Persisted download permission resumes that download after reboot; it does not
become installation permission. An already confirmed installation may resume
after interruption when its verified payload and installation context remain
valid. A new release manifest never changes the payload of a confirmed job.

Validate package size/digest, ZIP paths/CRCs, SFO identity/version and available
space before promotion. Re-read installed SFO and a build/executable identity
after promotion before claiming success. Keep partial/failed work out of the
installed app. Handle relaunch/self-update only after the target is safe to
replace. Preserve the current app's functioning files on failed staging.

Browser ordinary-file downloading remains usable with native updates enabled.
The proposed default browser destination is `ux0:Downloads`; this is a builder
choice for review. User-supplied local VPKs are never deleted automatically.
Owned update cache/staging files have a separate cleanup policy after verified
completion, with durable recovery for interruption.

File Manager presents a concrete migration confirmation listing conflicts and
changes. It checks both configuration and resident modules when supported,
backs up config/binaries, verifies staged hashes, preserves unrelated directives
and atomically replaces the boot config. Never hot-load the replacement while
legacy hooks remain resident: require reboot, then verify runtime state.
Plugin upgrades retain the prior binary for recovery; an app launch is not an
opportunity to silently rewrite system plugin settings.

File Manager's existing local VPK installer remains available without this
optional plugin. When both services could handle the same native task, use an
explicit ownership/adapter boundary rather than competing task interception.
The builder may choose compatible reuse of the existing installer core or a
title-scoped delegation adapter, with tests proving only one task consumer.

## Native UI and firmware scope

Initial hardware-validation scope is retail firmware 3.65, the available Vita.
Other firmware versions must not execute unvalidated private offsets. Native
PAF dialogs use typed verified interfaces and deferred callback lifetimes;
do not assume manual opaque C structures are ABI-compatible. UI work stays on
the appropriate main thread; transfer, hashing and extraction stay off it.

`hide_store=1` is a request, honored only when the correct per-title native
control can be identified safely. Unsupported appearance features remain off
and are reported as unavailable, without reclassifying the installed app as
a system app. Earlier `CATEGORY=gda` produced missing LiveArea records/assets;
retain the working installable app classification unless independently validated.
New action buttons in the native top region are a research milestone, not a
promised stable v1 profile field. Do not change unrelated apps' controls.

## Installation performance

Record monotonic duration, bytes and entry counts for manifest retrieval,
download/local transfer, verification, metadata preparation, extraction, wait
for foreground/target exit and final promotion. Show real phase progress;
separate waiting for the user/LiveArea from active installation time.

Current evidence: local VPKs are streamed through a 64 KiB loopback transfer;
ZIP extraction reads in 64 KiB blocks and writes a 32 KiB inflater window;
each file attempts to create parent directories; extraction read callbacks
seek even when continuing sequential input. The native queue currently waits
for no foreground app before final promotion, while extracted data is ready.
CRC already uses a lookup table. Its 1 ms yield per MiB is not presumed to be
the bottleneck without a measurement.

Investigate avoiding redundant copies/full-file verification passes, caching
known created directories, skipping unnecessary seeks and selecting bounded
active-transfer buffers. Compute digests during bytes already being processed
where that preserves all verification guarantees. Initial implementation may
retain a verified download before extraction; speculative streaming extraction
or parallel SD writes are not required and must not be assumed faster.
Do not remove foreground/target-exit safety conditions without Vita evidence
that the supported promotion path permits it. Explain a required wait in UI.

Benchmark a small package, a >100 MiB package and many small entries on the same
Vita/storage. Record cold/warm cache conditions and median of three runs, keeping
network and user waiting separate. Preserve UI responsiveness and cancellation.
No numeric speedup is promised before comparison. Report measured gains and
remaining system-imposed promotion time; do not drop hashes/CRCs to gain speed.

## Provenance and release boundaries

FMLiveArea/File Manager code and Download Enabler GPL-3.0 components may be
adapted with license/credit preservation. VitaHomebrewUpdate explicitly grants
no repository-wide license beyond named third-party components: its service
implementation and binary must not be copied into this public unified project.
Reimplement required behavior; independently licensed PKGj/BearSSL/miniz
components may be used with their applicable notices. Runtime system resources
are dependencies, not Sony binaries to redistribute in the repository.

Deliver a reproducible plugin source/build and versioned release in LiveAreaPlus,
plus File Manager integration in its test branch. Bundle or pin the exact
plugin artifact with hash/version metadata; do not rely on an unversioned
latest binary during installation. Document the per-app contract and examples
for two independent repositories. Keep device logs/config backups out of Git.

## Acceptance and remaining builder choices

Host tests cover malformed/oversized metadata, foreign title IDs, old profile
compatibility, override precedence, ambiguous search names, failed checks,
partial downloads, bad digests/ZIP paths, cross-title queue isolation, restart
recovery and config migration rollback. ARM builds verify target ABI imports.
On the Vita, validate cold/warm boot, search, ordinary browser downloads,
native update of an older actual build, final installed identity and the
performance cases. A parser/build pass is not a hardware success claim.

The builder chooses implementation language/layout, pinned compatible libraries,
bounded caches and exact worker scheduling, favoring existing tested typed C++
and portable parsing/state logic. Investigate native UI feasibility early;
report unsupported capabilities rather than forcing incomplete private hooks.
Default configuration UX lives in File Manager; no separate settings VPK is
required. Manual plugin installation remains documented for other users.

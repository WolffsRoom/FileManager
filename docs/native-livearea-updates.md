# File Manager — LiveArea test channel

The `test` branch publishes `update/FILEMGR01-ver.xml`, generated from the exact
VPK in an immutable prerelease. The native feed contains APP_VER, CONTENT_ID,
size and SHA-1. A same-version build is not a newer native update.

## Current test status

VitaHomebrewUpdate 1.0.1 was **disabled on the test Vita after freezes during
launch**. Its own log reported hook status 1 (not READY), with private hook
signature mismatches. Fetching a manifest successfully did not establish that
the complete native install/start flow was compatible. Do not re-enable it on
this setup until the incompatibility has been isolated. The 1.03 release was
withdrawn. Version 1.04 remains available for testing the package and search.

The 3.65 code paths in Download Enabler and VitaHomebrewUpdate overlap at
`0x50A9E8` (HEAD/GET data) and `0x11644E` (export function). Those are the two
signature failures observed in the updater log. This establishes an overlap,
not proof of the sole cause of the freeze. Test the updater without Download
Enabler, preserve its file/config backup, and require status **2 (READY)**
before testing native installation. The setup script refuses simultaneous
activation of the two components.
Source: <https://github.com/TheOfficialFloW/VitaTweaks/tree/master/DownloadEnabler>.

The existing File Manager local VPK background installer is independent of that
external updater. It remains available. At launch, it resumes only jobs that
are actually queued/installing, after the initial listing is loaded. Completed
job directories no longer cause a cold Shell module injection during startup.

## Native search

`modules/livearea` now uses only the public AppMgr launch-URI import in SceShell.
It has no controller offsets, memory reads, database writes or polling thread.
The native search request for the default title (`File Manager`, `FileManager`,
`Gerenciador de arquivos`, including the SFO's nonbreaking spaces) goes to:

<https://wolffsroom.github.io/WolffsStore/WolffsRoom/FileManager/>

Both `search:` requests and the known Google search endpoints are accepted,
only when the query is an exact File Manager title. A different explicit title
ID, another application's name, malformed encoding and unrelated URLs pass
through. Custom user-renamed File Manager titles are not yet recognized.
The bridge is guarded for the tested retail 3.65 Shell NID.

`scripts/install-livearea.ps1` defaults to **search only**. It backs up the
configuration, preserves other plugin directives, verifies uploaded hashes and
requires a reboot to load the changed Shell component. It does not install or
enable the external updater in that mode. Recovery copies are under
`ux0:data/FileManager/backups/livearea-<timestamp>/` and `ur0:tai/`.

## Publishing

1. Increase `VITA_VERSION` for a newer native update.
2. Build and run `python3 tools/make_livearea_feed.py build/FileManager.vpk TAG`.
3. Publish the exact generated VPK filename and both XML files in the tagged
   GitHub prerelease; push the generated feed and source to `test`.
4. Verify the public asset hash and stable raw feed. GitHub's raw cache can
   take five minutes to reflect a new manifest.

`CATEGORY=gdc` identifies an installable non-game application. The earlier
`gda` system category was withdrawn after missing LiveArea records/assets.
The memory-card usage bar from Content Manager is still not implemented.

Reference for the external component (not redistributed in this VPK):
<https://github.com/zm2283145/VitaHomebrewUpdate/releases/tag/v1.0.1>.
Its documented client status `2` means READY; `-1`, `0`, `1` require fallback.

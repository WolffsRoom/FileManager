# File Manager — native LiveArea test channel

`FILEMGR01` keeps its native LiveArea. The `test` branch publishes the update
feed at `update/FILEMGR01-ver.xml`, and `sce_sys/homebrew_update.ini` points to
that stable raw GitHub URL. The final VPK is an immutable prerelease asset.
The XML records its actual APP_VER, CONTENT_ID, size and SHA-1; a branch push
alone does not publish a newer installable version.

## Components on the Vita

- **VitaHomebrewUpdate 1.0.1** from
  <https://github.com/zm2283145/VitaHomebrewUpdate/releases/tag/v1.0.1>
  handles the native update query, confirmation, BGDL download, verification,
  and installation. It is an external dependency, not redistributed in this VPK.
- **FMLiveArea** is built from `modules/livearea`. It registers Internet Search
  and Refresh for FILEMGR01 using SceLsdb, and redirects only FILEMGR01's native
  `search:` requests to
  <https://wolffsroom.github.io/WolffsStore/WolffsRoom/FileManager/>.
- The VPK uses `CATEGORY=gdc` (downloadable non-game application), preserving
  the title ID, stable content ID and native appmeta asset location. `gda` is
  reserved for system apps and was withdrawn after a Vita LiveArea error.
  The Plus button and native controls still require a hardware check.
- File Manager's existing background installer remains responsible for local
  VPK operations. The native release updater uses its own title-scoped queue.

Both Shell components require retail firmware **3.65** and a restart after
installation/replacement. FMLiveArea checks the exact Shell NID. Before reading
its controller it asks the kernel whether the whole address range is readable;
membership in the loader's ELF segments is not required. An unavailable
controller does not prevent registration of the per-title search URL.
It leaves all other titles and URIs unchanged. The update service's patched
LiveArea prologue is intentionally not used as a second signature check.

The bridge restores the per-title search/reload entries when a native LiveArea
refresh replaces them. File Manager displays its local self-update receipt on
its own PAF notice page, without opening a system common dialog during launch.

Do not combine VitaHomebrewUpdate with VitaDB Downloader's `vdb_daemon.suprx`;
this is an upstream documented incompatibility. The installer refuses that
combination and preserves `ur0:tai/config.txt` before changing it.

## Publishing a test update

1. Increase the numeric `VITA_VERSION` when publishing a newer native update.
   A new timestamp with the same APP_VER is insufficient for the native service.
2. Build the VPK and run:

   ```sh
   python3 tools/make_livearea_feed.py build/FileManager.vpk v1.03-test-YYYYMMDD
   ```

3. Commit the code and generated feed to `test`. Publish a prerelease pointing
   to that commit, with the exact VPK named
   `FILEMGR01-01.03-FileManager.vpk`, plus both generated XML files.
4. Verify the public raw feed, release asset size/hash and the installed title's
   version. Never rebuild or alter the asset after generating the feed.

Use the native refresh control to check updates. If a newer version is found,
the service presents the native update/download flow. When the installed
version matches the feed, it must not suggest reinstalling an older build.

## Installation and recovery

`scripts/install-livearea.ps1` stages the two components through FTP and verifies
their hashes before updating the config. It never rewrites other plugin lines,
the boot configuration, or app.db. Backups are stored under
`ux0:data/FileManager/backups/livearea-<timestamp>/`.
The script can also stage the per-title INI into the current installation so
an older File Manager can discover the newly published test release.

After reboot, check `ux0:data/FileManager/livearea.log` and the upstream service
log under `ux0:data/VitaHomebrewUpdate/`. Restore the saved config to undo the
Shell integration. The VPK's normal file-management functions do not require
the release updater plugin.

Provenance: <https://github.com/zm2283145/VitaHomebrewUpdate> documents the 3.65
controller offsets/signatures and native update behavior. SceLsdb data formats
and APIs follow <https://github.com/vitasdk/vita-headers>. FMLiveArea is original
File Manager integration code; the upstream updater binary remains separately
obtained from its official release and checked against its published SHA-256.

# LiveAreaPlus integration work in progress

The standalone plugin is being implemented in WolffsRoom/LiveAreaPlus. Native
update controls and full migration/settings integration are not ready to enable.
The File Manager search bridge and Download Enabler on the test Vita have not
been replaced by this branch.

This worktree currently adds bounded read-position tracking and a directory
cache to the native VPK extractor, with separate active extraction, foreground
wait and promotion timing. It preserves the existing ZIP safety/CRC checks,
buffer sizes, metadata handling and foreground requirement before promotion.
Its resident installer module builds successfully with VitaSDK.

The VPK now includes `sce_sys/liveareaplus.ini`, declaring File Manager's search
URL, independent test update feed and optional store-hiding request. This is
metadata only: an absent or unsupported plugin leaves native behavior intact.
The legacy update INI remains for compatibility.

The shared helpers have host tests for sequential/short reads, read errors,
directory cache hits/failures and phase accounting. The existing File Manager
ZIP regression also passes for a >100 MiB payload, ZIP64, traversal, bad CRC,
wrong metadata CRC and a write error. Runtime speed on the Vita is not measured.

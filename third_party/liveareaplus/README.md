# LiveAreaPlus portable helpers

GPL-3.0-or-later, WolffsRoom. Source: https://github.com/WolffsRoom/LiveAreaPlus

This source snapshot supplies bounded extraction I/O accounting and directory
caching. Tests in LiveAreaPlus exercise short reads, seek errors and directory
creation failures. A failed operation is never cached as success. This does not
enable the experimental LiveAreaPlus native updater.

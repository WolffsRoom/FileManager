# File Manager FTP maintenance

Source: https://github.com/xerpi/libftpvita
Upstream revision: 77a1d39c1d6f11a55fe65a6ed9fe707bff5ede4b
MIT license retained in LICENSE. Public API and file formats unchanged.

Local changes: shutdown snapshots bounded thread IDs while aborting sockets,
then releases the client-list mutex before joining. All exit paths unlink
exactly once. Client socket closure and the snapshot share the list lock.
Four concurrent control sessions maximum; 256 KiB file buffers per transfer
instead of 4 MiB. Check allocation/thread/socket startup failures and create
the listener before returning from init. Use a signed read result, cap the
command token, reserve receive-buffer terminator, and stop file loops during
shutdown. File Manager status callbacks use an independent mutex (never the
lifecycle gate held by shutdown) and at most one reverse-DNS worker.

Hardware freeze causality remains unconfirmed. Host tests cover concurrent
disconnect/shutdown and the prior lock-order failure; Vita testing required.

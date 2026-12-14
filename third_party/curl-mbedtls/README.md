# Verified HTTPS dependency

This prefix initially came from the separately licensed curl/Mbed TLS dependency
of `G:/SDKVita/YouTubeVita`. No YouTube application or GPL wrapper code is used.
curl 8.21.0 and Mbed TLS sources, the VitaSDK patch, license notices and
original build provenance are retained under `share/`.

The initial 3.6.5 reference was upgraded to Mbed TLS 3.6.8 before distribution,
including its client certificate and TLS handshake fixes. Its source SHA-256 is
`bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b`,
matching the official GitHub release asset digest. The Vita portability patch
was adapted to 3.6.8; it changes entropy/socket/time portability only.

File Manager links the absolute archive paths in this directory. The matching
Mbed TLS is built locally, without modifying the global VitaSDK installation.
Its Vita entropy patch uses VitaSDK `getentropy`; verification is never disabled.
The app loads `app0:resource/cacert.pem` from the separately documented Mozilla
CA bundle. HTTPS requests cannot redirect to HTTP; user-entered HTTP URLs remain
supported.

Rebuild using Bash with VitaSDK, CMake, git, curl, tar, Python 3 and sha256sum available:

```
bash third_party/curl-mbedtls/build-tools/build-curl-mbedtls.sh
```

The script validates the pinned source and patch hashes before compiling both
libraries. Rebuilding requires network access to the pinned upstream archives.
`share/BUILD-PROVENANCE.txt` records upstream input hashes; it is not a claim
that the native LiveArea updater or browser has been validated on hardware.

# Public root certificate data

Source: <https://curl.se/ca/cacert.pem>, Mozilla CA Extract dated 2026-12-03.
SHA-256: `e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12`.
The downloaded bundle was checked against curl's published SHA-256 over HTTPS.

The data and generated trust-anchor representation retain MPL-2.0; see
LICENSE-MPL-2.0.txt and <https://curl.se/docs/caextract.html>. The exact input
is retained for reproducible generation; builds do not silently refresh it.
File Manager packages the PEM unchanged as `resource/cacert.pem`. LiveAreaPlus
also retains this input and generates its BearSSL anchors using public X.509
APIs. No private keys or machine-specific trust-store contents are used.

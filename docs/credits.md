# Credits

File Manager is possible because of the following developers, libraries, applications and reference repositories:

## Foundations and implementation references

- **[TheFloW](https://github.com/TheOfficialFloW)** and VitaShell contributors - original [VitaShell](https://github.com/TheOfficialFloW/VitaShell) file-manager code, VPK workflow and system modules.
- **[WolffsRoom](https://github.com/WolffsRoom)** - [FMVita](https://github.com/WolffsRoom/FMVita), the File Manager redesign, integration and development.
- **[GrapheneCt](https://github.com/GrapheneCt)** - [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE), [NetStream](https://github.com/GrapheneCt/NetStream), EMPVA and the core ScePaf research/reference implementation used by this project.
- **[Muhammad Ibrahim / Ibrahim778](https://github.com/Ibrahim778)** - [Better Homebrew Browser](https://github.com/Ibrahim778/BetterHomebrewBrowser), used as an additional ScePaf implementation reference.
- **[ing156](https://github.com/ing156)** - [VitaPlane](https://github.com/ing156/VitaPlane), used as an interface and behavior reference; no VitaPlane UI code is included.
- **Files prototype** - the earlier local ScePaf file-manager prototype that supplied the initial LiveArea workflow and was used to validate the new architecture.

## Libraries and toolchain

- **[TagLib contributors](https://taglib.org/)** — audio metadata and artwork editing; vendored 1.13.1 source and licenses are in `third_party/taglib/`.
- **[Thealexbarney / LibAtrac9](https://github.com/Thealexbarney/LibAtrac9)** — AT9 decoding, with upstream revision and license retained.
- **[curl contributors](https://github.com/curl/curl)**, **[Mbed TLS contributors](https://github.com/Mbed-TLS/mbedtls)** and **Mozilla** — app-side HTTPS transport and public CA data, with pinned sources, patches and notices under `third_party/`.
- **[miniz contributors](https://github.com/richgel999/miniz)** — the resident ZIP extraction backend.

- **[xerpi](https://github.com/xerpi)** - [libftpvita](https://github.com/xerpi/libftpvita) and the original libvita2d ecosystem.
- **[VitaSDK contributors](https://github.com/vitasdk)** - compiler toolchain, platform headers, stubs, packaging tools and the `vitasdk/vitasdk` build image.
- **[Tim Kientzle and libarchive contributors](https://github.com/libarchive/libarchive)** - archive extraction used by VPK installation.
- **[PNG Development Group](https://github.com/pnggroup/libpng)** - libpng image support.
- **[Jean-loup Gailly and Mark Adler](https://github.com/madler/zlib)** - zlib compression.
- **[Yann Collet and Meta](https://github.com/facebook/zstd)** - Zstandard compression.
- **[Lasse Collin and the Tukaani Project](https://tukaani.org/xz/)** - XZ Utils/liblzma.
- **[Julian Seward](https://sourceware.org/bzip2/)** - bzip2 compression.
- **[OpenSSL Project](https://www.openssl.org/)** - libcrypto.
- **[James Clark and Expat maintainers](https://github.com/libexpat/libexpat)** - Expat XML parser.
- **[Daniel Beer](https://github.com/dlbeer/quirc)** - `quirc`, used for rear-camera QR code recognition and decoding.
- **[Python Software Foundation](https://www.python.org/)** - Python runtime used by the RCO and resource tools.
- **[Pillow contributors](https://python-pillow.github.io/)** - image processing used by the LiveArea asset generator.
- **[Kitware and CMake contributors](https://cmake.org/)** - CMake build system.
- **[Docker](https://www.docker.com/)** - reproducible VitaSDK build environment.

## Assets, validation and development support

- **[Vita3K contributors](https://github.com/Vita3K/Vita3K)** - firmware/resource inspection and validation environment. Vita3K does not run the ScePaf application itself.
- **[Icons8](https://icons8.com/)** - source of interface icons adapted from the Liquid Glass icon family.
- **Google Gemini** and **Anthropic Claude** - development support for debugging, analysis, prototyping and implementation.
- **OpenAI Codex** - development support, repository review and release preparation.

All third-party components remain under their respective licenses. File Manager is distributed under the [GNU General Public License v3.0](../LICENSE).

## Recent test-build work

The following references also support newer locally tested work; see [project status](status.md) for the distinction from published source:

- **[libjpeg-turbo contributors](https://libjpeg-turbo.org/)** — JPEG decoding used by the newer crop implementation; upstream notices are retained with that implementation.
- **[robin994 / LiveAreaDesigner](https://github.com/robin994/LiveAreaDesigner)** — numeric firmware-layout metadata used by the static template preview. Firmware RCO resources are not redistributed with the preview.
- **[Wolff's Room / LiveAreaPlus](https://github.com/WolffsRoom/LiveAreaPlus)** — companion shared-service development. Native update discovery, remote downloads and local installation have separate implementation and validation requirements.

Thanks to the members of the **Wolff's Room Discord** who helped test features, reproduce bugs and check behavior on real hardware.

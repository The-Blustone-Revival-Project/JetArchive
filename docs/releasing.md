# Release verification

Run the Windows and Linux builds from the source tree for the same commit. Run all four CTest suites, including PowerShell, and build the binary ZIPs with CPack. Execute the packaged CLI on each target and verify that the installed CMake package can link an external program. Keep Windows and Linux test output alongside the release artifacts.

Use [the corpus runner](../tests/corpus.py) against local APK and pack fixtures for byte-identical round trips. APKs, extracted game assets, server state, emulator artifacts, and signing keys stay out of release packages.

The 1.0.0 Windows package uses static zlib 1.3.1 and the system BCrypt provider. Include the corresponding unmodified zlib source archive with the source distribution for that binary. The Linux package uses system zlib and OpenSSL 3. The packages contain the CLI, static library, headers, CMake package files, PowerShell module, and license notices.

Build the project source ZIP from the reviewed Git commit with `git archive`. Generate SHA-256 checksums for the source and binary packages. Publish only when the source repository and release destination have been selected. Document the tested and unverified game-loading paths in [the compatibility report](bluestone-compatibility.md).

## 1.0.0 verification

- Windows x64 with MSVC and Ubuntu 24.04 x64 under WSL 2 with GCC 13 each passed the library, C API, CLI, and PowerShell tests. Each build repacked the same 864 supplied JET and JT2 files byte for byte. The Linux environment was imported from the [Ubuntu Base image](https://cdimage.ubuntu.com/ubuntu-base/releases/24.04/release/).
- The CLI ran from both extracted binary ZIPs. A separate C program located each packaged library through CMake, linked it, and passed its C API smoke test.
- The Linux build passed all four suites under AddressSanitizer and UndefinedBehaviorSanitizer.
- The BlueStacks A/B test used the pre-release catalog with eight-digit IDs. The first public catalog schema is version 1 with 16-digit IDs. The public schema uses the same resource wrapper and placement, and still needs an in-game check.
- The two genuine JT2 companion pairs in the 1.5.0.2 APK passed offline catalog append, verification, extraction, and removal. All 220 S2 fragment IDs still resolved to their companion I2V2 images after catalog append. The four source packs were restored byte for byte after catalog removal. These checks establish archive-tool behavior for those JT2 pairs. The emulator A/B result covers the local JET path in the compatibility report.

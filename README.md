# JetArchive

JetArchive is a C++20 library and command-line tool for Blustone JET and JT2 archives, with a PowerShell 7 module. The source is licensed under the [GNU General Public License version 3](COPYING). Game binaries and assets are excluded from the repository.

## Build and test

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    ctest --test-dir build -C Release --output-on-failure
    cmake --install build --config Release --prefix out

Install zlib 1.2.9 or later development headers and libraries before configuring. Linux also requires OpenSSL 3 Crypto. Windows uses the system BCrypt provider. The Windows CI job supplies zlib through vcpkg. PowerShell 7 must be on PATH for its CTest suite to be registered.

Installed programs can use `find_package(JetArchive CONFIG REQUIRED)` and link `JetArchive::jetarchive`. The [C API](include/jetarchive/archive.h) uses opaque handles and UTF-8. The [C++ API](include/jetarchive/archive.hpp) exposes value types and exceptions.

## CLI

    jetarc --version
    jetarc list sample.jet --json
    jetarc verify sample.jet
    jetarc extract sample.jet native:Portrait resource.rw
    jetarc extract-all sample.jet new-directory
    jetarc create new.jet
    jetarc add new.jet resource.rw
    jetarc replace new.jet resource updated.rw
    jetarc delete new.jet resource
    jetarc repack sample.jet copy.jet

Select a logical resource by native name (`Portrait` or `native:Portrait`), exact catalog filename (`filename:Portrait.png`), or zero-based position (`#INDEX`). Ambiguous native IDs require an index. Native names use Blustone's case-insensitive base-38 conversion. Listings display the full 64-bit ID in hexadecimal for diagnostics.

When adding a file, the input stem supplies the native name unless you pass `--native NAME`. A native name has one to twelve characters from digits, letters, periods, and underscores. The engine treats `[` as an alias for the period. When the catalog is enabled, the input filename is recorded automatically. Specify `--filename FILENAME` to override it and opt into a catalog if needed.

Single extraction uses the catalog filename in the current directory when you omit the output path. Bulk extraction uses the catalog filenames inside a new directory. Unnamed entries receive generated names. Catalog filenames must be safe, flat filenames, and bulk extraction rejects collisions. Payloads are copied byte for byte, including native type prefixes and wrapper headers. A filename such as `HelloWorld.png` provides no image-format conversion.

Edits preserve encoded blocks for untouched entries, verify a temporary sibling file, and publish it by filesystem replacement. CLI writers cooperate through a sibling `.jetarc-lock` directory. Remove a leftover lock only after confirming no writer is active. The current reader loads archives into memory, with limits of 1 GiB per archive and 256 MiB per logical resource.

## Embedded catalog

    jetarc catalog sample.jet enable
    jetarc filename sample.jet native:Portrait HunterPortrait.i2
    jetarc extract sample.jet filename:HunterPortrait.i2
    jetarc catalog sample.jet remove

Enabling the catalog or assigning a nonempty filename opts into a game-facing archive change. The local `UI_MAIN.jet` loading path passed an A/B test in Blustone Instrumented with the earlier catalog schema. The new schema uses the same wrapper and placement and has yet to be exercised in-game. Stock-client, JT2 companion, and CDN compatibility remain unverified. The catalog is the **last logical resource**, consumes one uncompressed RW block, and uses the reserved ID `00000000ffffffff`. Embedding fails if a normal entry already uses that ID. See the [compatibility report](docs/bluestone-compatibility.md).

The wrapped payload starts with `JetArchive-Catalog/1` followed by LF. Each normal resource has one UTF-8 tab-separated row in archive order. The columns are lowercase 16-digit ID, decimal logical size, lowercase SHA-256 of the complete decoded native payload, and optional filename. Recreate catalogs made with pre-release builds from their original packs. Hashes detect changes to indexed payloads. Authenticating the catalog requires external trust.

## PowerShell

Place `jetarc` on PATH or set `JETARC_PATH` to its full path. Import the module from the source checkout or the installed `share/JetArchive/powershell` directory.

    Import-Module ./powershell/JetArchive/JetArchive.psd1
    'sample.jet' | Get-JetEntry
    Test-JetArchive sample.jet
    Expand-JetArchive sample.jet ./output
    Expand-JetArchive sample.jet -Selector native:Portrait
    Remove-JetEntry sample.jet native:Portrait -WhatIf

The unit and integration tests use synthetic data. The [optional corpus test](tests/corpus.py) adds byte-for-byte repack checks with locally supplied APKs and unpacked packs.

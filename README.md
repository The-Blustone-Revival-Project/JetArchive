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

    jetarc list sample.jet --json
    jetarc verify sample.jet
    jetarc extract sample.jet 1234abcd resource.rw
    jetarc extract-all sample.jet new-directory
    jetarc create new.jet
    jetarc add new.jet 1234abcd resource.rw
    jetarc replace new.jet 1234abcd updated.rw
    jetarc delete new.jet 1234abcd
    jetarc repack sample.jet copy.jet

Select a logical resource by hexadecimal ID, `#INDEX` (zero-based), or `name:NAME`. Ambiguous IDs require an index. Extracted native payloads include type prefixes and wrapper headers. Bulk extraction uses flat numeric filenames in a new directory. Catalog names never become extraction paths. Image conversion and cross-pack dependency validation are outside the current archive editor.

Edits preserve encoded blocks for untouched entries, verify a temporary sibling file, and publish it by filesystem replacement. CLI writers cooperate through a sibling `.jetarc-lock` directory. Remove a leftover lock only after confirming no writer is active. The current reader loads archives into memory, with limits of 1 GiB per archive and 256 MiB per logical resource.

## Embedded catalog

    jetarc catalog sample.jet enable
    jetarc name sample.jet 1234abcd HunterPortrait
    jetarc extract sample.jet name:HunterPortrait portrait.i2
    jetarc catalog sample.jet remove

Enabling the catalog or assigning a nonempty name opts into a game-facing archive change. The local `UI_MAIN.jet` loading path passed an A/B test in Blustone Instrumented. Stock-client, JT2 companion, and CDN compatibility remain unverified. The catalog is the **last logical resource**, consumes one uncompressed RW block, and uses the reserved ID `ffffffff`. Embedding fails if a normal entry already uses that ID. See the [compatibility report](docs/bluestone-compatibility.md).

The wrapped payload starts with `JetArchive-Catalog/1` followed by LF. Each normal resource has one UTF-8 tab-separated row in archive order. The columns are lowercase eight-digit ID, decimal logical size, lowercase SHA-256 of the complete decoded native payload, and optional name. Names affect only the catalog and tool selectors. Hashes detect changes to indexed payloads. Authenticating the catalog requires external trust.

## PowerShell

Place `jetarc` on PATH or set `JETARC_PATH` to its full path. Import the module from the source checkout or the installed `share/JetArchive/powershell` directory.

    Import-Module ./powershell/JetArchive/JetArchive.psd1
    'sample.jet' | Get-JetEntry
    Test-JetArchive sample.jet
    Expand-JetArchive sample.jet ./output
    Remove-JetEntry sample.jet 1234abcd -WhatIf

The unit and integration tests use synthetic data. The [optional corpus test](tests/corpus.py) adds byte-for-byte repack checks with locally supplied APKs and unpacked packs.

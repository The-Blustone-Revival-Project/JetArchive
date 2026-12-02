# Blustone compatibility test

Tested on BlueStacks Pie 64-bit with the separate Blustone Instrumented 2.8.0.1+15 client and the local E6 replica server at upstream commit `9185195`. The stock installation was left installed. The server used a separate state file.

Two freshly signed diagnostic APKs used separate application IDs. Comparing their ZIP members showed only two changed members, the manifest for application identity and `assets/UI_MAIN.jet` for the catalog. The pack was seeded into each application's local directory by the instrumented client's existing startup routine.

| Pack | Bytes | SHA-256 |
| --- | ---: | --- |
| Control | 9,321,947 | `1c558ba647706630154d7c2e022ee77bd2d358b55f48d06b26b66b59ffbad531` |
| Catalog | 9,382,639 | `ec939d9ce4cbe390052d558e6cd54a4255484e80a6ef835331087d931dc13813` |

The catalog pack retains every byte of the control pack followed by a 60,692-byte RW block with ID `ffffffff`. JetArchive verified the catalog's 761 entries before installation. Instrumented seed events reported the expected sizes for both app copies.

The catalog build signed in as a local guest, finished its initial download, and rendered the main menu. The menu layout references `UI_MA_BG_SK`, `UI_MA_BG_MT`, and other sprites that map to `UI_MAIN.jet` in the recovered pack inventory. Selecting Airport opened its dialogue. The runtime evidence is the seeded pack size and the rendered UI. Per-entry native registration was not captured.

The control build signed in and began its initial download. It was still downloading when the timed session ended, so the full screen-to-screen comparison remains open.

This test targets the locally loaded JET pack. Stock-client parity, JT2 companion packs, and CDN size or checksum acceptance require separate tests.

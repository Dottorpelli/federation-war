# Source inventory

| Component | Origin |
| --- | --- |
| Public baseline | [re-stta 0.3.2](https://github.com/maluramichael/re-stta/tree/4de6dc5cdf23a97ae2becd38c508d2681d1135b1) by Michael Malura |
| Fullscreen pointer adaptation | [re-stta upstream change](https://github.com/maluramichael/re-stta/commit/c1192257c1a46a6ca3a60e8fe2dec9a15a73c3a5) |
| Cumulative revision | `33321e58651fd3ce84c321604749ab12a9ab29de` · build 160 |
| Default renderer | `overlay/modern/` includes the host, Win32 interface, CMake files and component credits |
| Updater | English 3.4.0, anonymous public Releases and their matching source tags |

`source-inputs.json` identifies the overlay and renderer by SHA-256,
size and Git blob ID. `distribution-inputs.json` inventories the public
updater, notices, documentation, tooling and manual validation workflow.
`release.json` identifies the accepted game archive and symbols, and
`fw-stable.json` binds the game ZIP to its internal manifest.

The upstream Git tree and NVIDIA SDK are external dependencies. The source
archive contains no game data, repository history or prebuilt host or SDK.
See [BUILDING.md](BUILDING.md), [ARTWORK.md](ARTWORK.md) and [NOTICE](NOTICE).

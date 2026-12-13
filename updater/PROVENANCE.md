# Updater source provenance

This application adapts the owner's previously supplied
`FW-Updater-v2-Source.zip` (`fw-updater-src/`), recovered for this distribution.
Its original files were `main.go`, `gui_windows.go`, `platform_windows.go`,
`platform_other.go`, `main_test.go`, `go.mod` and `README.txt`.

The Win32 interface, visual layout, atomic replacement mechanism, installation
journal, backup format, recovery and rollback logic derive from that updater.
The public version translates the interface and diagnostics into English,
replaces private Actions discovery with public stable Releases, removes the
token/DPAPI/CLI authentication path, validates descriptor and cumulative package
hashes, fixes the reviewed payload and preservation policy, and adds regression
coverage. It does not derive its UI from the older Wave 9 game launcher.

The inherited archive supplied no separate license file. The maintainer has
chosen Apache-2.0 for the owner-authored updater source and documentation in
this public distribution; see the public repository's root `LICENSE` and
`NOTICE`. This choice does not infer a third-party license or relicense the
original commercial game's material.

The updater itself contains no original game art, audio, models, textures,
executable, extracted image data or player saves. Its interface is drawn using
native Windows controls, local system fonts and programmatically drawn shapes.
It has no third-party Go module dependencies. Go standard-library and toolchain
components remain subject to the Go project's BSD-style license notices.

Version 3.0.1 adds the exact rank-v6 payload paths used by the accepted HD
release while retaining v5 compatibility and all preservation rules. No other
installation, authentication, backup or rollback behaviour changes.

Version 3.1.0 starts from the public 3.0.1 updater at Federation War source
commit `46f55c45584956240dca27b4aa034205f4643858`. It adds named public release
selection, reviewed local-package identities, explicit local provenance and
campaign compatibility notices while retaining the transaction and preservation
rules. Candidate game packages remain local imports; they are not published by
the updater.

The Federation eagle and roundel are newly authored vector geometry rendered
by `emblem.go`, with antialiasing and native Win32 bitmap/icon adapters. They
are drawn in code from the requested Federation symbol, not copied from an
extracted game bitmap. No original texture or image-generation dependency is
embedded in the executable.

Version 3.1.1 adds the exact ten Veteran Honors medal asset names, the v0.1.7
catalog identity and matching runtime-DLL pair, and bounded detection of the
new career save section. Its downgrade notices explain the loss of the ten
new awards after saving in an older runtime. The real-package gates cover the
accepted 139-file package while retaining the reviewed 109-file predecessors.
No authentication, transaction, backup, preservation or rollback mechanism
changes are included.

Version 3.1.3 extends the 3.1.2 English release updater with the reviewed
G7.3 archive and DLL-pair identities. It keeps the 185-path package policy,
anonymous public feed, installer journal and campaign compatibility checks.
The game ZIP, optional renderer and updater executable remain separate.

Version 3.1.4 adds the reviewed G7.6 #137 ZIP, manifest and matched DLLs
to the public catalog. Standard installations open the re-stta 0.3.1
settings dialog. Manual installations retain direct launch. Public release
discovery and the existing file preservation and rollback rules are unchanged.

Version 3.2.0 adds the 189-file G8.2 release. It verifies the complete ZIP,
manifest and the six pinned game and renderer files for the new version.
Renderer files participate in the existing backup and rollback transaction.
The NVIDIA runtime and license remain separate from the Go updater.

Version 3.3.0 recognizes the 192 files in Operation Service Record. The catalog pairs each renderer with its own DLLs and checks the new medal art. It warns before a downgrade that could lose the FWServiceV1 and FWSkyMarshalV1 records.

Version 3.4.0 adds Operation Hive Surge, refreshes the public list on startup
and checks compatible future builds against the selected tag's release.json.
Only the public project supplies this data. No executable replacement or
background installation is performed.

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

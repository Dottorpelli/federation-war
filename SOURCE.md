# Source distribution

## What corresponds to the runtime

The cumulative runtime is generated from two identified inputs:

1. Public upstream **re-stta 0.3.1**, commit
   `86b09fb9666b5cdabc0cf05d503260a80d25c5e6`, from
   <https://github.com/maluramichael/re-stta>.
2. The complete Federation War cumulative overlay from runtime revision
   `5f3b6256ac42742d7a07b189e405d20ddae2c95a`, exported into `overlay/`.

The source bundle contains every overlay Python module, C/C++ header, test
source and test-generation template needed by `apply.py`, plus all six INI
defaults and the artwork generator inputs. Each exported input is recorded
with its original Git blob identity, SHA-256 and size in `source-inputs.json`.
The exporter verifies those identities against the exact runtime source tree
before writing the public snapshot.

Upstream source is fetched by its full commit identity during preparation.
The bundle is therefore a complete **mod source bundle with a pinned public
upstream dependency**, rather than an offline copy of the entire upstream
repository. No private Git repository or private access token is needed to
rebuild it. See [BUILDING.md](BUILDING.md).

## Cumulative scope

The overlay covers both shipped DLLs: career/rank/medal changes, HUD scaling and
detail, optional visual changes, nest pressure, four-squad ownership and saves,
campaign integration, formation and interface changes, and all four-device
equipment paths, briefing selection, ammunition capacity and mission keyboard
commands. The v0.1.5 crowd-stability changes cover renderer buffer safeguards,
recoverable path-search exhaustion, native neighbour-collector regression
coverage, the corrected nest-spawn coordinate transfer and bounded transfers
into full route nodes. The HD front-end target, rank-v6 atlas density, adaptive
bitmap icons and higher-density native font frames are included with their
regressions. The v0.1.6 source reconstruction, 1440p mission target, compact HUD,
model refinement, longer draw LOD and terrain detail policies are also included.
These 139 inputs are the complete cumulative runtime source set.

The original exact-checkout and clean-tree guards in `apply.py` remain intact.
The build helper adds a prominent Federation War modification notice to each
changed upstream source file after applying the overlay. It retains existing
copyright and attribution notices. The source inputs themselves remain
byte-identical to their recorded identities.

## What is excluded

- Private repository history, account data, credentials and development logs.
- Unrelated experiments, earlier source branches and private design documents.
- Original-game binaries, memory images, textures, models, missions, voices,
  fonts and locally extracted data.
- Original-art diagnostic screenshots and reconstructions.
- Saves, user portraits, launcher settings and updater state/backups.

The source ZIP contains public documentation in place of historical development
notes. The runtime ZIP retains its matching English technical notes;
the public installation and channel instructions in [INSTALL.md](INSTALL.md)
describe the stable distribution.

The public updater source is included separately in `updater/`. Its provenance
and release-tool input hashes are recorded separately from the runtime overlay
inputs listed in `source-inputs.json`, so a new updater does not change the
identity of the already tested DLL package.

## Release maintenance

The updater's current stable payload policy admits the 109 paths in this
release's manifest and their explicit preserve/replace modes. A future release
that adds an installation path or changes one of those modes must update the
updater policy and ship a compatible client. Run that candidate package through
the updater's real-package policy test before publication. Source snapshots and
draft releases are reviewed before a maintainer manually publishes a stable
release; experimental builds are not automatically promoted.

## Reproducibility and limits

The package and two distributed DLLs are identified by their exact SHA-256
hashes. The source snapshot, upstream pin and build commands let reviewers
rebuild the corresponding code and run the native regression programs.
Bit-for-bit identical newly compiled DLLs are not promised across Visual
Studio, Windows SDK or linker versions; the published bytes are retained from
the tested runtime build.

Apache-2.0 permits source and object redistribution subject to its conditions;
it does not require publishing private repository history. This source bundle
is provided so the cumulative mod can be reviewed and rebuilt. The complete
license is in [LICENSE](LICENSE), with upstream attribution in [NOTICE](NOTICE).
Artwork has the separate scope described in [ARTWORK.md](ARTWORK.md).

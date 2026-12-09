# Federation War v0.1.1

Initial public stable distribution — 9 December 2026.

This release publishes the cumulative runtime revision
`de726a18d1116cc018129ae25178f0bac73b7eae` for the **re-stta 0.3.1 rebuild**.
The downloadable game package is byte-for-byte identical to the already tested
runtime package; only its public filename is new. The mod's `v0.1.1` version
does not change the required upstream version.

## Release preparation correction

The v0.1.0 candidate remained an **unpublished draft** after the Windows
publication gate found that Python normalized backslashes in archive member
names used by the publisher and its test fixtures. It was never promoted to
the public stable channel.

v0.1.1 checks the original ZIP member names before platform normalization and
uses archive fixtures with literal filename bytes. This correction concerns
the maintainer publication tools and their regression coverage. The cumulative
game package and `FW-Updater.exe` remain byte-for-byte unchanged. The earlier
v0.1.0 source tag is retained without moving it; v0.1.1 identifies the corrected
public source snapshot and release metadata.

## Latest fixes

- **Squad labels:** 1, 2, 3 and 4 are placed in their own plates in briefing and
  mission views. The text path converts from native widget coordinates to the
  rendering view, including nonzero origins and HUD scaling.
- **Four-device frames:** both the normal equipment frame and its gold selection
  highlight surround all four device slots. The native end caps and stock
  column are retained.
- **Equipment assignment:** cloned controls inherit the native drag category and
  accepted-category mask. Native hit testing, dropping, assignment and item
  replacement have been exercised for all four visible control centers,
  including the two original controls after relocation.
- **Briefing space:** reserve, tactical map and Xenograph panels fit above the
  four-row deployment panel. The deployment count, title and Auto Select
  control have their own space. Map markers follow the resized map; Xenograph
  image and text capacity are preserved.
- **Equipment clipping:** the soldier preview is proportionally reframed above
  the loadout, quantity labels have a safe inset, and the reset control remains
  inside its panel.

## Cumulative features

Four squads grow through the campaign to 24 ordinary troopers plus four
specialists. Four device slots accompany the two native weapon slots, with
expanded campaign supplies and compatible load/save metadata. Configurable
careers, fifteen visible grades, extra medal rules and authored rank/medal
artwork are included.

The release also includes configurable HUD scale and detail, optional runtime
visual enhancement, campaign nest-pressure settings, and crowd-path checks and
diagnostics. See [README.md](README.md) for the feature overview and
[INSTALL.md](INSTALL.md) for settings and save compatibility.

## Validation

The runtime build completed on Windows x86. All **27** test executables passed.
The latest interface-specific results were:

| Test area | Passed checks |
| --- | ---: |
| Platoon interface geometry | 154,422 |
| Label rendering path and tactical-map data | 930 |
| Equipment layout | 93 |
| Equipment normal/selected frame | 66 |
| Extracted native mission equipment instructions | 926 |
| Extracted native briefing hit/drop/assignment path | 197 |

The equipment tests execute x86 instructions extracted from the applied source.
Engine allocation, catalog and messaging boundaries are represented by test
components. Rendering-path tests include 100%, 150% and 200% scales, nonzero
origins and odd viewport dimensions. The package's 109 manifest entries were
verified, and both DLLs are PE32 x86 files from the same build.

The separate English updater 3.0.0 passed all **17** Windows test cases with
Go 1.27.5, including installation and rollback of the actual cumulative
package. The Windows x86 GUI executable was reproduced byte for byte by a
Linux cross-build using the same Go version and flags. These updater checks
have not included an interactive GUI session or a live public-channel test.

These checks do not replace interactive playtesting. The latest corrections
have not yet completed an interactive session on the player's PC. The crowded
Whiskey Outpost crash has not been conclusively reproduced, and the native
2,000-record unit-pool limit remains. Field Endurance's medal rule is reserved.
Expanded saves require a compatible expanded runtime.

## Release identities

| Component | SHA-256 |
| --- | --- |
| `Federation-War-v0.1.1.zip` | `698814d69cd323c8a95e0dcbfb6328f3bc7f366b33275252861da7b96459a346` |
| `stta-re.dll` | `9c3cfbbe0c5f14a9d6f844a65c8829742a89ba3210282de54c7db74b5288a817` |
| `D3D.dll` | `b854e7784a5700482348019ee8f9e3750ed132cce3060fd18e976443c102b05c` |

The stable descriptor, package, public updater and corresponding source are
separate release assets. Download the package or updater to install the mod.
The source archive is for reviewing and rebuilding it.

## Attribution

re-stta is developed by Michael Malura: [malura.de](https://malura.de),
[upstream project](https://github.com/maluramichael/re-stta).
Retain the Apache-2.0 license and NOTICE accompanying the release.
Federation War is an independent modification; original game data and
third-party trademarks remain with their respective owners.

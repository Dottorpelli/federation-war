# Federation War v0.1.2

Briefing selection and carried ammunition — 9 December 2026.

This cumulative release uses runtime revision
`8775dee553b7f828281a6903c6d5f602e13dd182` for the **re-stta 0.3.1 rebuild**.
It includes all earlier Federation War changes. The public package retains the
exact bytes of the matching tested Windows artifact; the upstream version
remains 0.3.1.

## Briefing selection

Normal interface refreshes now retain the selected soldier. Previously, a
button's state-clearing message could be interpreted as a fresh click on its
portrait, returning selection to the lieutenant. The handler now responds to
the native activation message. Explicit portrait clicks and equipment changes
continue through their original native paths.

## More carried ammunition

Finite Terran weapons receive **30% more carried magazine capacity**, starting
from their native allowance. The result is rounded to the nearest whole
magazine, with half-magazine ties rounded upward:

| Native allowance | New allowance |
| ---: | ---: |
| 1 magazine | 1 magazine |
| 2 magazines | 3 magazines |
| 4 magazines | 5 magazines |
| 5 magazines | 7 magazines |
| 8 magazines | 10 magazines |
| 10 magazines | 13 magazines |

The rounded result means the percentage change for an individual weapon can
differ from exactly 30%. The original armor and combat-harness rules select the
starting allowance; their existing benefits and restrictions remain. Twin-gun
suits and weapons sharing an ammunition family keep their native accounting.

Deployment, ammunition HUD denominators and supply deficits use the same
capacity query. Rounds per magazine, damage, firing speed, reload behavior and
the cost of each native supply grant are unchanged. The original distinction
between loaded and reserve clips is retained, including the native ability to
refill the reserve while a magazine is loaded.

This change needs no new configuration file or updater. It does not replace
original weapon attributes, increase device charges or modify enemy weapons.
Reading an existing save does not refill or repeatedly multiply its current
ammunition. A fresh deployment or normal resupply uses the enlarged allowance.

## Retained cumulative features

- Four squads grow through the campaign to **24 ordinary troopers and four
  specialists**. Each squad supports six ordinary members and one specialist.
- **Four device slots** accompany the two native weapon slots. Briefing
  assignment, normal and gold frames, mission targeting/consumption, and save
  metadata cover the complete row.
- Campaign supplies expand with native progression, including six designators
  and field binoculars in campaign one and twelve from C2M1.
- Squad labels **1–4**, the continuous side control, and the briefing
  reserve/map/Xenograph layout retain the earlier corrections.
- Careers, fifteen visible grades, extra medal rules, authored rank/medal art,
  HUD scale/detail, optional visual enhancement, nest-pressure settings, and
  crowd-path checks and diagnostics remain included.

See [README.md](README.md) for the full overview and [INSTALL.md](INSTALL.md)
for settings, installation and save compatibility.

## Validation

Both DLLs built on Windows x86, and all **30** native test programs passed.
The three added programs cover briefing selection, portable ammunition rules
and extracted native ammunition paths:

| Added test area | Passed checks |
| --- | ---: |
| Native briefing state and activation | 1,508 |
| Ammunition capacity rules | 25 |
| Native ammunition deployment, reload, HUD and supply | 634 |

The complete target list and additional interface-check counts are recorded in
`release.json`.

The native ammunition test runs production capacity, deployment, reload, HUD
and supply functions, together with the extracted x86 grant/deficit branches.
It checks separate and shared reserves, twin guns, paid supply budgets, native
armor/harness selection, installed custom clip counts and unchanged saved
state. The selection test exercises native message routing and the extracted
click path. Engine allocation, catalog and messaging boundaries are represented
by controlled fixtures.

Existing equipment tests exercise hit testing, drag/drop, assignment, mission
targeting, cancellation and consumption. Rendering-path tests include 100%,
150% and 200% scales, nonzero origins and odd viewport dimensions. The package
retains **109 manifest entries** and the source bundle has **114 cumulative
runtime inputs**.

The English updater remains **3.0.0**, with unchanged executable bytes and file
policy. Its original Windows build passed **17** tests using Go 1.27.5, and the
executable was reproduced byte for byte with the same cross-build toolchain.
The public publication gate also runs its real-package policy, installation and
rollback tests against this release's new game package. Existing public updater
3.0.0 installations can use this release without replacing the updater first.

These checks do not replace interactive playtesting. The new corrections have
not completed an interactive session on the player's PC. The crowded Whiskey
Outpost crash has not been conclusively reproduced, and the native
2,000-record unit-pool limit remains. Field Endurance's medal rule is reserved.
Expanded saves require a compatible expanded runtime.

## Release identities and source

The release supplies the cumulative package, stable descriptor, matching debug
symbols, public updater and corresponding source as separate assets.
`release.json` and `release-audit.json` identify the runtime package, both DLLs
and symbols archive by exact SHA-256 and size. `SHA256SUMS.txt` covers the final
downloadable asset set. The source bundle also includes the unchanged updater
source and the public build/promotion tools.

The earlier v0.1.0 draft was held by the Windows publication gate; v0.1.1 fixed
the publisher's raw ZIP-path validation and became the preceding stable release.
Both earlier source tags retain their original identities. v0.1.2 is a new
cumulative runtime release, with its own source snapshot and binary hashes.

## Attribution

re-stta is developed by Michael Malura: [malura.de](https://malura.de),
[upstream project](https://github.com/maluramichael/re-stta).
Retain the Apache-2.0 license and NOTICE accompanying the release.
Federation War is an independent modification; original game data and
third-party trademarks remain with their respective owners.

# Technical changes and validation — v0.1.3

Mission keyboard commands — 9 December 2026.

This cumulative release uses runtime revision
`a87b64d09eb9047e00c50b367da7381a8cda2c65` for the **re-stta 0.3.1 rebuild**.
It includes all earlier Federation War changes. The public package retains the
exact bytes of the matching tested Windows artifact; the upstream version
remains 0.3.1.

## Mission keyboard commands

The four-squad HUD relocated the per-soldier command masks. One equivalent
address expression in the native keyboard-order path still read the old
location, so an enabled order could be rejected before reaching its button.
The correction makes that reader use the same relocated mask as the native
writer and tooltip path. It preserves the original key bindings, button
activation, selection rules and simulation commands.

This path includes Stop and related mission-order shortcuts. Formation and
quick-selection events use separate branches. A dedicated regression extracts
the actual keyboard dispatch, HUD eligibility and Stop action branches and
executes them on Windows x86; its controlled engine endpoints do not replace
interactive playtesting.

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

Both DLLs built on Windows x86, and all **31** native test programs passed.
The regression programs added across v0.1.2 and v0.1.3 cover briefing selection,
ammunition rules and native mission keyboard commands:

| Added test area | Passed checks |
| --- | ---: |
| Native briefing state and activation | 1,508 |
| Ammunition capacity rules | 25 |
| Native ammunition deployment, reload, HUD and supply | 634 |
| Native mission keyboard orders, command masks and Stop | 7,597 |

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
retains **109 manifest entries** and the source bundle has **116 cumulative
runtime inputs**.

The English updater remains **3.0.0**, with unchanged executable bytes and file
policy. Its original Windows build passed **17** tests using Go 1.27.5, and the
executable was reproduced byte for byte with the same cross-build toolchain.
The public publication gate also runs its real-package policy, installation and
rollback tests against this release's new game package. Existing public updater
3.0.0 installations can use this release without replacing the updater first.

These checks do not replace interactive playtesting. The owner reported that
the preceding v0.1.2 build and briefing fix worked during play, while identifying
the mission-shortcut regression corrected here. This v0.1.3 shortcut fix has
automated native coverage; no interactive acceptance is claimed for it. The
crowded Whiskey Outpost crash has not been conclusively reproduced, and the native
2,000-record unit-pool limit remains. Field Endurance's medal rule is reserved.
Expanded saves require a compatible expanded runtime.

## Release identities and source

The release supplies the cumulative package, stable descriptor, matching debug
symbols, public updater and corresponding source as separate assets.
`release.json` and `release-audit.json` identify the runtime package, both DLLs
and symbols archive by exact SHA-256 and size. `SHA256SUMS.txt` covers the final
downloadable asset set. The source bundle also includes the unchanged updater
source and the public build/promotion tools.

The preceding stable v0.1.2 release introduced the briefing-selection fix and
larger carried-ammunition allowance. This v0.1.3 update retains those changes
and restores mission-order shortcuts. Each release keeps its own immutable
source tag and binary identities.

## Attribution

re-stta is developed by Michael Malura: [malura.de](https://malura.de),
[upstream project](https://github.com/maluramichael/re-stta).
Retain the Apache-2.0 license and NOTICE accompanying the release.
Federation War is an independent modification; original game data and
third-party trademarks remain with their respective owners.

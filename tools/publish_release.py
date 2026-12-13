#!/usr/bin/env python3
"""Validate, stage and promote a public Federation War stable release.

Only maintainer commands read GH_TOKEN/GITHUB_TOKEN. The shipped game updater
is anonymous. Staging creates a draft and, if needed, an immutable version tag;
publication is a separate command after the checkout and updater are tested.
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from dataclasses import dataclass


MAX_ASSET = 512 << 20
MAX_JSON = 8 << 20
VERSION = re.compile(r"v(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\Z")
SHA256 = re.compile(r"[0-9a-f]{64}\Z")
COMMIT = re.compile(r"[0-9a-f]{40}\Z")
REPOSITORY = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]*/[A-Za-z0-9][A-Za-z0-9_.-]*\Z")
SHAREABLE = re.compile(r"FW-Updater-English-v(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.zip\Z")
OPTIONAL_ASSETS = {
    "README-UPDATER.md", "UPDATER-PROVENANCE.md", "BUILD-INFO.txt",
    "GO-LICENSE.txt", "GO-PATENTS.txt", "LICENSE", "NOTICE",
}
SOURCE_METADATA = {"source-inputs.json", "distribution-inputs.json", "release.json", "fw-stable.json"}
PUBLIC_DOCUMENTS = {"README.md", "INSTALL.md", "RELEASE_NOTES.md", "TECHNICAL_NOTES.md", "BUILDING.md", "SOURCE.md",
                    "ARTWORK.md", "MAINTAINING.md", "LICENSE", "NOTICE", ".gitattributes",
                    "GO-LICENSE.txt", "GO-PATENTS.txt"}


class ReleaseError(ValueError):
    """A validation or publication precondition failed; no secret is included."""


class GitHubError(ReleaseError):
    def __init__(self, status: int, method: str, path: str):
        self.status = status
        super().__init__(f"GitHub HTTP {status} during {method} {path}")


@dataclass
class ReleaseKit:
    directory: Path
    tag: str
    descriptor: dict
    audit: dict
    assets: dict[str, dict]


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def check(condition: bool, message: str) -> None:
    if not condition:
        raise ReleaseError(message)


def strict_json(data: bytes, label: str) -> dict:
    def unique(pairs):
        out = {}
        for key, value in pairs:
            check(key not in out, f"Duplicate JSON key in {label}: {key}")
            out[key] = value
        return out
    try:
        result = json.loads(data, object_pairs_hook=unique,
                            parse_constant=lambda value: (_ for _ in ()).throw(ReleaseError(f"Invalid JSON constant in {label}")))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise ReleaseError(f"Invalid JSON in {label}") from error
    check(isinstance(result, dict), f"Expected a JSON object in {label}")
    return result


def safe_relative(name: str) -> None:
    check(isinstance(name, str) and 0 < len(name) <= 220, "Invalid archive path")
    check(not name.startswith("/") and not any(c in name for c in '\\:<>"|?*\x00\r\n'), f"Unsafe archive path: {name!r}")
    for part in name.split("/"):
        check(part not in {"", ".", ".."} and not part.endswith((".", " ")), f"Unsafe archive path: {name!r}")
        stem = part.split(".", 1)[0].upper()
        check(stem not in {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"} and
              not re.fullmatch(r"(?:COM|LPT)[0-9]", stem), f"Reserved Windows path: {name!r}")


def no_links(path: Path) -> None:
    path = path.absolute()
    for part in (path, *path.parents):
        try:
            info = part.lstat()
        except FileNotFoundError:
            continue
        check(not stat.S_ISLNK(info.st_mode) and not
              (getattr(info, "st_file_attributes", 0) & 0x400), f"Linked path is not permitted: {part.name}")


def read_file(path: Path, limit: int = MAX_ASSET) -> bytes:
    no_links(path)
    info = path.stat()
    check(stat.S_ISREG(info.st_mode) and 0 < info.st_size <= limit, f"Invalid file or size: {path.name}")
    with path.open("rb") as handle:
        data = handle.read(limit + 1)
    check(0 < len(data) <= limit and len(data) == info.st_size, f"File changed while reading: {path.name}")
    return data


def zip_members(data: bytes, label: str, allowed_directories=()) -> dict[str, bytes]:
    out, seen, expanded = {}, set(), 0
    try:
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            check(0 < len(archive.infolist()) <= 4096, f"Invalid entry count in {label}")
            for entry in archive.infolist():
                # ZipInfo sanitizes filename before exposing it: on Windows it
                # rewrites backslashes, and on every platform it truncates NUL.
                # Validate the actual stored name before either transformation
                # can conceal a malformed archive entry.
                name = entry.orig_filename
                if entry.is_dir() and name in allowed_directories:
                    check(name == entry.filename and entry.file_size == 0 and not entry.flag_bits & 1 and
                          stat.S_IFMT(entry.external_attr >> 16) in {0, stat.S_IFDIR}, "Invalid reviewed directory marker")
                    safe_relative(name[:-1])
                    key = name.casefold()
                    check(key not in seen, "Duplicate reviewed directory marker")
                    seen.add(key)
                    continue
                safe_relative(name)
                check(name == entry.filename, f"Archive path was normalized in {label}: {name!r}")
                check(not entry.is_dir(), f"Directory entries are not needed in {label}")
                key = name.casefold()
                check(key not in seen, f"Duplicate archive path in {label}: {name}")
                seen.add(key)
                kind = stat.S_IFMT(entry.external_attr >> 16)
                check(kind in {0, stat.S_IFREG} and not entry.flag_bits & 1, f"Linked, special or encrypted file in {label}")
                expanded += entry.file_size
                check(expanded <= MAX_ASSET and entry.file_size <= MAX_ASSET, f"Expanded archive too large: {label}")
                content = archive.read(entry)
                check(len(content) == entry.file_size, f"Incorrect entry size in {label}")
                out[name] = content
    except (zipfile.BadZipFile, RuntimeError, NotImplementedError) as error:
        raise ReleaseError(f"Invalid ZIP archive: {label}") from error
    return out


G82_COMMIT = "d77eefcbd8abf35d0299f5dbc9b9ea762dcef2c5"
G82_PACKAGE = "ee14119b5a465fa86fbf2e6d0c31ac5ca46d35b0b6ef500014156992682d84b7"
G82_RENDERER = {
    "FederationWar/Renderer/FW-Renderer.exe": "a20305599d3d3b5e6c833ec93b5b7fb4d21fde73f33e51962ce6862b202200f2",
    "FederationWar/Renderer/NOTICE.txt": "cb6c752786796dd519c2a98c6d797eefe7cd1fd910d6a1b15acce594133b85e9",
    "FederationWar/Renderer/NVIDIA-DLSS-LICENSE.txt": "d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0",
    "FederationWar/Renderer/nvngx_dlss.dll": "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"
}


G810_COMMIT = "5bdf09fef0fd12d75a53331079487fc848835a06"
G810_PACKAGE = "9a82139131c3a179ab68952194ce4c2e7fb864a616c9516361e010e346943d0e"
G810_RENDERER = {
    "FederationWar/Renderer/FW-Renderer.exe": "f28b2737b34865dcd38b74059da1c1a85ff84b44511ff17f4e74ac2dc98e15eb",
    "FederationWar/Renderer/NOTICE.txt": "6d1bf817dbf31280abe9e3f4e647d4ac9b063ccdbc5352a74965abc144df1050",
    "FederationWar/Renderer/NVIDIA-DLSS-LICENSE.txt": "d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0",
    "FederationWar/Renderer/nvngx_dlss.dll": "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"
}
G810_MEDALS = {
    "FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd.png": "ad3093c16ab296c139c847b004d0bbb6dc5221bea475d2501d8a34367616f759",
    "FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd.ppm": "191d77583309dfc217e81435d9e398b307e706ce5c03bab013301622ce7f57b9",
    "FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd_l.ppm": "191d77583309dfc217e81435d9e398b307e706ce5c03bab013301622ce7f57b9"
}


G814_COMMIT = "121cc639c6e86b8dd4872db5b13e7fc5198d8333"
G814_PACKAGE = "9c4e1f1e215f3f4a7208dc349e866c9f7275c0cd3ddba9ad9d9059e9c4a04984"
G814_RENDERER = {
    "FederationWar/Renderer/FW-Renderer.exe": "474b42feff36348a4a467bbd76e8e72c058dcc7922e93efed606eb5341736254",
    "FederationWar/Renderer/NOTICE.txt": "38534ee95076777ad1db8b211caed3a8cd6c95db6b8c4661e3ed11e289af3960",
    "FederationWar/Renderer/NVIDIA-DLSS-LICENSE.txt": "d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0",
    "FederationWar/Renderer/nvngx_dlss.dll": "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"
}
G814_MEDALS = {
    "FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd.png": "ad3093c16ab296c139c847b004d0bbb6dc5221bea475d2501d8a34367616f759",
    "FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd.ppm": "191d77583309dfc217e81435d9e398b307e706ce5c03bab013301622ce7f57b9",
    "FederationWar/medals/classic-v3/31_SkyMarshalCommendation_v3_hd_l.ppm": "191d77583309dfc217e81435d9e398b307e706ce5c03bab013301622ce7f57b9"
}


G816_COMMIT = "d295b9d114abe1832a5a3ba4f666b14dffd342c1"
G816_PACKAGE = "ba799b54a3b04afec8f2ed9fbb9d627b264b0cebcdf97039e9fa8e20046ee702"
G816_RENDERER = {
    "FederationWar/Renderer/FW-Renderer.exe": "a63a4642f9623b2c90fc6c2956e88fa4348183aa1c19b214d95eb959cd837845",
    "FederationWar/Renderer/NOTICE.txt": "23f2a0208d9a50d17b4e37d8126e9d787e09653cb2e49a756d3603516ed8a014",
    "FederationWar/Renderer/NVIDIA-DLSS-LICENSE.txt": "d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0",
    "FederationWar/Renderer/nvngx_dlss.dll": "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"
}
G816_MEDALS = G814_MEDALS


def payload_modes() -> dict[str, str]:
    replace = {
        "stta-re.dll", "d3d.dll", "federationwar/progression.ini", "federationwar/ranks.ini",
        "briefing-layout.md", "crowd-stability.md", "equipment-expansion.md", "hud-detail.md",
        "mission-hive-audit.md", "platoon-expansion.md", "re-stta-license.txt", "re-stta-notice.txt",
        "readme-career.md", "sha256.txt", "visual-upgrade.md",
    }
    medals = ["00_SealOfReturn", "01_FlintNeedle", "02_WatchOrbit", "03_CopperBreach", "04_BlackMeridian",
              "05_BughouseI", "06_KlendathuService", "07_AssaultQualified", "08_FieldEndurance", "09_SectionLeader",
              "10_ArachnidReaper", "11_ExterminationCross", "12_VeteranStar", "13_MasterOfArms", "14_LivingLegend",
              "15_IronVanguard", "16_CampaignLaureate", "17_Stormbreaker", "18_SteelGuardian", "19_FederationParagon"]
    for medal in medals:
        replace.update("federationwar/medals/" + medal.lower() + suffix for suffix in ("_hd.png", "_hd.ppm", "_hd_l.ppm"))
    # Explicit reviewed Arsenal & Doctrine paths; old paths stay valid.
    replace.update(['arsenal-doctrine.md', 'federationwar/medals/classic-v3/00_sealofreturn_v3_hd.png', 'federationwar/medals/classic-v3/00_sealofreturn_v3_hd.ppm', 'federationwar/medals/classic-v3/00_sealofreturn_v3_hd_l.ppm', 'federationwar/medals/classic-v3/01_flintneedle_v3_hd.png', 'federationwar/medals/classic-v3/01_flintneedle_v3_hd.ppm', 'federationwar/medals/classic-v3/01_flintneedle_v3_hd_l.ppm', 'federationwar/medals/classic-v3/02_watchorbit_v3_hd.png', 'federationwar/medals/classic-v3/02_watchorbit_v3_hd.ppm', 'federationwar/medals/classic-v3/02_watchorbit_v3_hd_l.ppm', 'federationwar/medals/classic-v3/03_copperbreach_v3_hd.png', 'federationwar/medals/classic-v3/03_copperbreach_v3_hd.ppm', 'federationwar/medals/classic-v3/03_copperbreach_v3_hd_l.ppm', 'federationwar/medals/classic-v3/04_blackmeridian_v3_hd.png', 'federationwar/medals/classic-v3/04_blackmeridian_v3_hd.ppm', 'federationwar/medals/classic-v3/04_blackmeridian_v3_hd_l.ppm', 'federationwar/medals/classic-v3/05_bughousei_v3_hd.png', 'federationwar/medals/classic-v3/05_bughousei_v3_hd.ppm', 'federationwar/medals/classic-v3/05_bughousei_v3_hd_l.ppm', 'federationwar/medals/classic-v3/06_klendathuservice_v3_hd.png', 'federationwar/medals/classic-v3/06_klendathuservice_v3_hd.ppm', 'federationwar/medals/classic-v3/06_klendathuservice_v3_hd_l.ppm', 'federationwar/medals/classic-v3/07_assaultqualified_v3_hd.png', 'federationwar/medals/classic-v3/07_assaultqualified_v3_hd.ppm', 'federationwar/medals/classic-v3/07_assaultqualified_v3_hd_l.ppm', 'federationwar/medals/classic-v3/08_fieldendurance_v3_hd.png', 'federationwar/medals/classic-v3/08_fieldendurance_v3_hd.ppm', 'federationwar/medals/classic-v3/08_fieldendurance_v3_hd_l.ppm', 'federationwar/medals/classic-v3/09_sectionleader_v3_hd.png', 'federationwar/medals/classic-v3/09_sectionleader_v3_hd.ppm', 'federationwar/medals/classic-v3/09_sectionleader_v3_hd_l.ppm', 'federationwar/medals/classic-v3/10_arachnidreaper_v3_hd.png', 'federationwar/medals/classic-v3/10_arachnidreaper_v3_hd.ppm', 'federationwar/medals/classic-v3/10_arachnidreaper_v3_hd_l.ppm', 'federationwar/medals/classic-v3/11_exterminationcross_v3_hd.png', 'federationwar/medals/classic-v3/11_exterminationcross_v3_hd.ppm', 'federationwar/medals/classic-v3/11_exterminationcross_v3_hd_l.ppm', 'federationwar/medals/classic-v3/12_veteranstar_v3_hd.png', 'federationwar/medals/classic-v3/12_veteranstar_v3_hd.ppm', 'federationwar/medals/classic-v3/12_veteranstar_v3_hd_l.ppm', 'federationwar/medals/classic-v3/13_masterofarms_v3_hd.png', 'federationwar/medals/classic-v3/13_masterofarms_v3_hd.ppm', 'federationwar/medals/classic-v3/13_masterofarms_v3_hd_l.ppm', 'federationwar/medals/classic-v3/14_livinglegend_v3_hd.png', 'federationwar/medals/classic-v3/14_livinglegend_v3_hd.ppm', 'federationwar/medals/classic-v3/14_livinglegend_v3_hd_l.ppm', 'federationwar/medals/classic-v3/15_ironvanguard_v3_hd.png', 'federationwar/medals/classic-v3/15_ironvanguard_v3_hd.ppm', 'federationwar/medals/classic-v3/15_ironvanguard_v3_hd_l.ppm', 'federationwar/medals/classic-v3/16_campaignlaureate_v3_hd.png', 'federationwar/medals/classic-v3/16_campaignlaureate_v3_hd.ppm', 'federationwar/medals/classic-v3/16_campaignlaureate_v3_hd_l.ppm', 'federationwar/medals/classic-v3/17_stormbreaker_v3_hd.png', 'federationwar/medals/classic-v3/17_stormbreaker_v3_hd.ppm', 'federationwar/medals/classic-v3/17_stormbreaker_v3_hd_l.ppm', 'federationwar/medals/classic-v3/18_steelguardian_v3_hd.png', 'federationwar/medals/classic-v3/18_steelguardian_v3_hd.ppm', 'federationwar/medals/classic-v3/18_steelguardian_v3_hd_l.ppm', 'federationwar/medals/classic-v3/19_federationparagon_v3_hd.png', 'federationwar/medals/classic-v3/19_federationparagon_v3_hd.ppm', 'federationwar/medals/classic-v3/19_federationparagon_v3_hd_l.ppm', 'federationwar/medals/classic-v3/20_scourgeofhive_v3_hd.png', 'federationwar/medals/classic-v3/20_scourgeofhive_v3_hd.ppm', 'federationwar/medals/classic-v3/20_scourgeofhive_v3_hd_l.ppm', 'federationwar/medals/classic-v3/21_eternalwatch_v3_hd.png', 'federationwar/medals/classic-v3/21_eternalwatch_v3_hd.ppm', 'federationwar/medals/classic-v3/21_eternalwatch_v3_hd_l.ppm', 'federationwar/medals/classic-v3/22_bastionterra_v3_hd.png', 'federationwar/medals/classic-v3/22_bastionterra_v3_hd.ppm', 'federationwar/medals/classic-v3/22_bastionterra_v3_hd_l.ppm', 'federationwar/medals/classic-v3/23_spearhead_v3_hd.png', 'federationwar/medals/classic-v3/23_spearhead_v3_hd.ppm', 'federationwar/medals/classic-v3/23_spearhead_v3_hd_l.ppm', 'federationwar/medals/classic-v3/24_klendathucross_v3_hd.png', 'federationwar/medals/classic-v3/24_klendathucross_v3_hd.ppm', 'federationwar/medals/classic-v3/24_klendathucross_v3_hd_l.ppm', 'federationwar/medals/classic-v3/25_fieldengineer_v3_hd.png', 'federationwar/medals/classic-v3/25_fieldengineer_v3_hd.ppm', 'federationwar/medals/classic-v3/25_fieldengineer_v3_hd_l.ppm', 'federationwar/medals/classic-v3/26_combatmedic_v3_hd.png', 'federationwar/medals/classic-v3/26_combatmedic_v3_hd.ppm', 'federationwar/medals/classic-v3/26_combatmedic_v3_hd_l.ppm', 'federationwar/medals/classic-v3/27_fieldengineerii_v3_hd.png', 'federationwar/medals/classic-v3/27_fieldengineerii_v3_hd.ppm', 'federationwar/medals/classic-v3/27_fieldengineerii_v3_hd_l.ppm', 'federationwar/medals/classic-v3/28_combatmedicii_v3_hd.png', 'federationwar/medals/classic-v3/28_combatmedicii_v3_hd.ppm', 'federationwar/medals/classic-v3/28_combatmedicii_v3_hd_l.ppm', 'federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd.png', 'federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd.ppm', 'federationwar/medals/classic-v3/29_fieldengineeriii_v3_hd_l.ppm', 'federationwar/medals/classic-v3/30_combatmediciii_v3_hd.png', 'federationwar/medals/classic-v3/30_combatmediciii_v3_hd.ppm', 'federationwar/medals/classic-v3/30_combatmediciii_v3_hd_l.ppm', 'federationwar/modules/emergency_trauma.png', 'federationwar/modules/emergency_trauma.ppm', 'federationwar/modules/emergency_trauma_l.ppm', 'federationwar/modules/powered_mobility.png', 'federationwar/modules/powered_mobility.ppm', 'federationwar/modules/powered_mobility_l.ppm', 'federationwar/modules/reactive_armor.png', 'federationwar/modules/reactive_armor.ppm', 'federationwar/modules/reactive_armor_l.ppm', 'federationwar/modules/tactical_uplink.png', 'federationwar/modules/tactical_uplink.ppm', 'federationwar/modules/tactical_uplink_l.ppm'])
    for version in (5, 6):
        for grade in range(15):
            replace.update(f"federationwar/ranks/grade{grade:02d}_v{version}{suffix}" for suffix in (".png", ".ppm", "_hd.png", "_l.ppm"))
    modes = dict.fromkeys(replace, "replace")
    modes.update({"federationwar/" + name + ".ini": "preserve" for name in ("medals", "ui", "enemies", "visuals")})
    return modes


def validate_descriptor(value: dict) -> str:
    check(set(value) == {"schema", "channel", "runtime_channel", "version", "commit", "package", "manifest_sha256"}, "Unexpected stable descriptor fields")
    check(type(value["schema"]) is int and value["schema"] == 1 and value["channel"] == "stable" and
          value["runtime_channel"] == "legacy-0.3.1", "Descriptor is not the supported stable legacy channel")
    tag = value["version"]
    check(isinstance(tag, str) and VERSION.fullmatch(tag) is not None, "Invalid stable version tag")
    check(isinstance(value["commit"], str) and COMMIT.fullmatch(value["commit"]) is not None, "Invalid runtime commit")
    package = value["package"]
    check(isinstance(package, dict) and set(package) == {"name", "sha256", "size"}, "Invalid package metadata")
    check(package["name"] == f"Federation-War-{tag}.zip", "Unexpected runtime package name")
    check(isinstance(package["sha256"], str) and SHA256.fullmatch(package["sha256"]) is not None and
          isinstance(value["manifest_sha256"], str) and SHA256.fullmatch(value["manifest_sha256"]) is not None, "Invalid descriptor SHA-256")
    check(type(package["size"]) is int and 0 < package["size"] <= MAX_ASSET, "Invalid package size")
    return tag


def verify_runtime(data: bytes, descriptor: dict) -> tuple[dict, dict[str, bytes]]:
    package = descriptor["package"]
    check(len(data) == package["size"] and digest(data) == package["sha256"], "Runtime ZIP hash or size differs from the descriptor")
    # PowerShell emits one empty directory in these exact reviewed packages.
    reviewed = {
        ("d77eefcbd8abf35d0299f5dbc9b9ea762dcef2c5", "66c8cd11c4be49dc03b8f26b2bed45e05df9fcfa0ba23892c507a0b4d79c585f"),
        ("303a64648942070b43743c985192c382b0d4743c", "42a78c557f369f885fa4f67ad1e533ec01421f11c3ed4877cc697f7d680e2e83"),
        ("4ed5b655f2b9ad07f5d4b5148a4c7b8ec15c2efb", "e1792edb343a90b61bc005ed6aaf9e2449ec2a13dc9844d4fbf5b5f9b05e6b30"),
        ("f523bc0121303c6ccb3ce4c0d1f6ee855a580d62", "029dade7b328f18d00a83a4c2079e0c07d90e4c30d5ffa342f883abe73b68cc8"),
    }
    directories = ("FederationWar/medals/",) if (descriptor["commit"], package["sha256"]) in reviewed else ()
    files = zip_members(data, package["name"], directories)
    check("fw-update.json" in files, "Runtime ZIP has no manifest")
    check(digest(files["fw-update.json"]) == descriptor["manifest_sha256"], "Runtime manifest SHA-256 differs from the descriptor")
    manifest = strict_json(files["fw-update.json"], "fw-update.json")
    check(set(manifest) == {"schema", "channel", "commit", "files"} and type(manifest["schema"]) is int and
          manifest["schema"] == 1 and manifest["channel"] == "legacy-0.3.1" and manifest["commit"] == descriptor["commit"], "Runtime manifest identity differs")
    check(isinstance(manifest["files"], list) and 0 < len(manifest["files"]) < 2048, "Invalid runtime manifest file list")
    listed, policy = set(), payload_modes()
    if descriptor["commit"] == G82_COMMIT and package["sha256"] == G82_PACKAGE:
        check(len(manifest["files"]) == 189, "Incomplete G8.2 release")
        for path, pin in G82_RENDERER.items():
            check(path in files and digest(files[path]) == pin, "Incorrect G8.2 renderer component")
            policy[path.casefold()] = "replace"
    if descriptor["commit"] == G810_COMMIT:
        check(package["sha256"] == G810_PACKAGE and len(manifest["files"]) == 192, "Incomplete G8.10 release")
        for path, pin in (G810_RENDERER | G810_MEDALS).items():
            check(path in files and digest(files[path]) == pin, "Incorrect G8.10 renderer or medal")
            policy[path.casefold()] = "replace"
    if descriptor["commit"] == G814_COMMIT:
        check(package["sha256"] == G814_PACKAGE and len(manifest["files"]) == 192, "Incomplete G8.14 release")
        for path, pin in (G814_RENDERER | G814_MEDALS).items():
            check(path in files and digest(files[path]) == pin, "Incorrect G8.14 renderer or medal")
            policy[path.casefold()] = "replace"
    if descriptor["commit"] == G816_COMMIT:
        check(package["sha256"] == G816_PACKAGE and len(manifest["files"]) == 192, "Incomplete G8.16 release")
        for path, pin in (G816_RENDERER | G816_MEDALS).items():
            check(path in files and digest(files[path]) == pin, "Incorrect G8.16 renderer or medal")
            policy[path.casefold()] = "replace"
    for entry in manifest["files"]:
        check(isinstance(entry, dict) and set(entry) == {"path", "sha256", "mode"}, "Invalid runtime manifest entry")
        path = entry["path"]
        safe_relative(path)
        key = path.casefold()
        check(key not in listed and key in policy and entry["mode"] == policy[key], f"Unreviewed path, duplicate or wrong preservation mode: {path}")
        listed.add(key)
        check(path in files and isinstance(entry["sha256"], str) and SHA256.fullmatch(entry["sha256"]) is not None and
              digest(files[path]) == entry["sha256"], f"Runtime file hash mismatch: {path}")
    check({entry["path"] for entry in manifest["files"]} == set(files) - {"fw-update.json"}, "Runtime ZIP has missing or unlisted files")
    check(all(name in files and files[name] for name in ("stta-re.dll", "D3D.dll")), "Both matching runtime DLLs are required")
    return manifest, files


def verify_pe(data: bytes) -> None:
    check(len(data) >= 256 and data[:2] == b"MZ", "FW-Updater.exe is not a PE executable")
    offset = struct.unpack_from("<I", data, 0x3C)[0]
    check(0x40 <= offset <= len(data) - 24 and data[offset:offset + 4] == b"PE\0\0", "Invalid updater PE signature")
    machine, sections = struct.unpack_from("<HH", data, offset + 4)
    optional_size, flags = struct.unpack_from("<HH", data, offset + 20)
    check(machine == 0x14C and 0 < sections <= 96 and optional_size >= 96 and
          offset + 24 + optional_size + sections * 40 <= len(data), "Updater must be a complete Win32 x86 PE")
    magic = struct.unpack_from("<H", data, offset + 24)[0]
    subsystem = struct.unpack_from("<H", data, offset + 24 + 68)[0]
    check(magic == 0x10B and subsystem == 2 and flags & 2 and not flags & 0x2000, "Updater must be a Win32 GUI executable, not a DLL or console app")


def source_inventory(manifest: dict, files: dict[str, bytes], label: str, git_blobs: bool) -> set[str]:
    check(type(manifest.get("schema")) is int and manifest["schema"] == 1 and isinstance(manifest.get("files"), list), f"Invalid {label}")
    listed = set()
    for entry in manifest["files"]:
        expected = {"path", "sha256", "size", "git_blob"} if git_blobs else {"path", "sha256", "size"}
        check(isinstance(entry, dict) and set(entry) == expected, f"Invalid entry in {label}")
        path = entry["path"]
        safe_relative(path)
        check(path not in listed and path in files, f"Missing or duplicate source entry: {path}")
        listed.add(path)
        data = files[path]
        check(type(entry["size"]) is int and entry["size"] == len(data) and entry["sha256"] == digest(data), f"Source hash or size mismatch: {path}")
        if git_blobs:
            actual = hashlib.sha1(b"blob " + str(len(data)).encode("ascii") + b"\0" + data).hexdigest()
            check(entry["git_blob"] == actual, f"Source Git blob mismatch: {path}")
    return listed


def reviewed_source_path(path: str, runtime_input: bool) -> bool:
    parts = path.split("/")
    if runtime_input:
        # This authored native-editor fixture is included by the cumulative
        # equipment adapter. Do not admit unrelated .inc or original data files.
        # Reviewed CPU shadow headers, Win32 bridge and optional host source only.
        if path in {
            "overlay/artwork/command/31_SkyMarshalCommendation_hd.png",
            "overlay/modern/mission_photo.h",
            "overlay/modern/CMakeLists.txt",
            "overlay/modern/NOTICE.txt",
            "overlay/modern/apply_modern.py",
            "overlay/modern/apply_raster.py",
            "overlay/modern/client_test.cpp",
            "overlay/modern/frame.h",
            "overlay/modern/legacy_scene.h",
            "overlay/modern/modern_client.h",
            "overlay/modern/ngx.cmake",
            "overlay/modern/ngx_backend.cpp",
            "overlay/modern/ngx_backend.h",
            "overlay/modern/raster.h",
            "overlay/modern/renderer.cpp",
            "overlay/modern/scene_pixels.h",
            "overlay/modern/temporal.h",
            "overlay/modern/world_capture.h",
            "overlay/modern/world_fixture.h",
            "overlay/modern/world_gpu.h",
            "overlay/modern/world_packet.h",
            "overlay/shadow-lab/fw_shadow_batch.h",
            "overlay/shadow-lab/fw_shadow_gpu_batch.h",
            "overlay/shadow-lab/fw_shadow_map_reference.h",
            "overlay/shadow-lab/fw_shadow_scene_wire.h",
            "overlay/shadow-lab/fw_shared_shadow_fixtures.h",
            "overlay/shadow-lab/fw_shared_shadow_scene.h",
        }:
            return True
        if path == "overlay/test_equipment_extensions_native_editor.inc":
            return True
        if len(parts) == 2 and parts[0] == "overlay" and Path(parts[1]).suffix in {".h", ".cpp", ".py"}:
            return True
        if len(parts) == 3 and parts[:2] == ["overlay", "config"]:
            return parts[2] in {name + ".ini" for name in ("enemies", "medals", "progression", "ranks", "ui", "visuals")}
        if len(parts) == 4 and parts[:3] == ["overlay", "artwork", "hd"]:
            return parts[3] == "sha256.json" or "federationwar/medals/" + parts[3].lower() in payload_modes() and parts[3].endswith(".png")
        return False
    if path in PUBLIC_DOCUMENTS:
        return True
    if len(parts) == 2 and parts[0] == "tools":
        return parts[1] in {"build_runtime.py", "publish_release.py", "test_publish_release.py"}
    if len(parts) == 3 and parts[:2] == [".github", "workflows"]:
        return Path(parts[2]).suffix in {".yml", ".yaml"}
    if len(parts) == 2 and parts[0] == "updater":
        return parts[1].endswith(".go") or parts[1] in {"go.mod", "go.sum", "VERSION-CATALOG.md"} or parts[1].startswith(("README", "PROVENANCE", "LICENSE", "NOTICE")) and Path(parts[1]).suffix in {"", ".md", ".txt"}
    return False


def compare_source_root(root: Path, files: dict[str, bytes]) -> None:
    no_links(root)
    check(root.is_dir(), "Source root is not a directory")
    if (root / ".git").exists():
        try:
            subprocess.run(["git", "-C", str(root), "diff", "--no-ext-diff", "--no-textconv", "--quiet", "HEAD", "--"], check=True,
                           capture_output=True)
            output = subprocess.run(["git", "-C", str(root), "ls-files", "-z", "--cached"], check=True,
                                    capture_output=True).stdout
            names = output.decode("utf-8").split("\0")
        except (OSError, UnicodeDecodeError, subprocess.CalledProcessError) as error:
            raise ReleaseError("Source checkout has tracked changes or could not be inventoried") from error
        tracked = {name for name in names if name}
    else:
        tracked = set()
        for path in root.rglob("*"):
            no_links(path)
            if path.is_file() and "__pycache__" not in path.relative_to(root).parts:
                tracked.add(path.relative_to(root).as_posix())
    check(tracked == set(files), "Source ZIP and source checkout have missing or extra tracked files")
    for name, data in files.items():
        check(read_file(root / name) == data, f"Source ZIP differs from the tested checkout: {name}")


def verify_source(data: bytes, descriptor: dict, audit: dict, source_root: Path | None) -> None:
    tag = descriptor["version"]
    archive = audit.get("source_archive")
    check(isinstance(archive, dict) and set(archive) == {"name", "sha256", "size"} and
          archive["name"] == f"Federation-War-{tag}-source.zip" and archive["sha256"] == digest(data) and
          type(archive["size"]) is int and archive["size"] == len(data), "Source ZIP identity differs from release audit")
    raw = zip_members(data, archive["name"])
    prefix = f"Federation-War-{tag}-source/"
    check(all(name.startswith(prefix) for name in raw), "Source ZIP must have its exact versioned root folder")
    files = {name[len(prefix):]: content for name, content in raw.items()}
    check(SOURCE_METADATA <= set(files), "Source ZIP lacks its build and distribution inventories")
    for name in files:
        safe_relative(name)
        check(not any(part.casefold() in {".git", "__pycache__", ".fw-updater", "sessione", "platoons", "portraits"}
                      for part in name.split("/")), f"Private, generated or player source path: {name}")
    source = strict_json(files["source-inputs.json"], "source-inputs.json")
    distribution = strict_json(files["distribution-inputs.json"], "distribution-inputs.json")
    release = strict_json(files["release.json"], "release.json")
    embedded_descriptor = strict_json(files["fw-stable.json"], "source fw-stable.json")
    check(source.get("version") == tag and source.get("runtime_commit") == descriptor["commit"] and
          distribution.get("version") == tag and embedded_descriptor == descriptor, "Source archive version or runtime identity differs")
    check(audit.get("source_inputs_sha256") == digest(files["source-inputs.json"]) and
          audit.get("distribution_inputs_sha256") == digest(files["distribution-inputs.json"]), "Source inventory hashes differ from release audit")
    source_paths = source_inventory(source, files, "source-inputs.json", True)
    distribution_paths = source_inventory(distribution, files, "distribution-inputs.json", False)
    check(not source_paths & distribution_paths and source_paths | distribution_paths | SOURCE_METADATA == set(files), "Source ZIP has missing or unlisted content")
    check(all(reviewed_source_path(path, True) for path in source_paths) and
          all(reviewed_source_path(path, False) for path in distribution_paths), "Source inventory contains unreviewed content or original game-data paths")
    for key in ("schema", "version", "channel", "runtime_commit", "package", "symbols", "manifest_sha256", "source_inputs_sha256", "distribution_inputs_sha256"):
        check(release.get(key) == audit.get(key), f"Embedded source release identity differs: {key}")
    if descriptor["commit"] == G814_COMMIT:
        for key in ("public_repository", "upstream_version", "name", "dlls", "renderer_pins", "updater_catalog", "manifest_entries"):
            check(release.get(key) == audit.get(key), f"Catalog and audit disagree on {key}")
        catalog = release.get("updater_catalog", {})
        check(catalog.get("schema") == 1 and catalog.get("save_family") == 5 and
              catalog.get("medals") == G814_MEDALS and release.get("renderer_pins") == G814_RENDERER,
              "Incomplete compatibility catalog")
    if descriptor["commit"] == G816_COMMIT:
        for key in ("public_repository", "upstream_version", "name", "dlls", "renderer_pins", "updater_catalog", "manifest_entries"):
            check(release.get(key) == audit.get(key), f"Catalog and audit disagree on {key}")
        catalog = release.get("updater_catalog", {})
        check(catalog.get("schema") == 1 and catalog.get("save_family") == 5 and
              catalog.get("medals") == G816_MEDALS and release.get("renderer_pins") == G816_RENDERER,
              "Incomplete compatibility catalog")
    check(audit.get("source_files") == len(source_paths) and audit.get("distribution_files") == len(distribution_paths), "Source entry counts differ from release audit")
    if source_root is not None:
        compare_source_root(source_root, files)


def required_assets(tag: str) -> set[str]:
    return {f"Federation-War-{tag}.zip", f"Federation-War-{tag}-source.zip", "fw-stable.json",
            "FW-Updater.exe", "release-audit.json", "SHA256SUMS.txt"}


def allowed_asset(name: str, tag: str) -> bool:
    return name in required_assets(tag) | OPTIONAL_ASSETS | {f"Federation-War-{tag}-symbols.zip"} or SHAREABLE.fullmatch(name) is not None


def read_checksums(data: bytes) -> dict[str, str]:
    try:
        lines = data.decode("ascii").splitlines()
    except UnicodeDecodeError as error:
        raise ReleaseError("Checksums must be ASCII") from error
    out, folded = {}, set()
    for line in lines:
        match = re.fullmatch(r"([0-9a-f]{64})  ([A-Za-z0-9_.-]+)", line)
        check(match is not None, "Invalid SHA256SUMS.txt line")
        sha, name = match.groups()
        check(name.casefold() not in folded and name != "SHA256SUMS.txt", "Duplicate or self-referential checksum")
        folded.add(name.casefold())
        out[name] = sha
    check(bool(out), "Empty checksum inventory")
    return out


def verify_directory(directory: Path, check_checksums: bool = True, source_root: Path | None = None) -> ReleaseKit:
    directory = Path(directory).absolute()
    no_links(directory)
    check(directory.is_dir(), "Release directory does not exist")
    names = set()
    for path in directory.iterdir():
        no_links(path)
        check(path.is_file() and path.name.casefold() not in {name.casefold() for name in names}, "Release directory contains a directory, link or duplicate name")
        names.add(path.name)
    descriptor = strict_json(read_file(directory / "fw-stable.json", MAX_JSON), "fw-stable.json")
    tag = validate_descriptor(descriptor)
    required = required_assets(tag) - (set() if check_checksums else {"SHA256SUMS.txt"})
    check(required <= names and all(allowed_asset(name, tag) for name in names), "Release directory has missing or unapproved assets")
    assets = {}
    for name in sorted(names):
        data = read_file(directory / name)
        assets[name] = {"sha256": digest(data), "size": len(data)}
    if check_checksums:
        checksums = read_checksums(read_file(directory / "SHA256SUMS.txt", MAX_JSON))
        check(set(checksums) == names - {"SHA256SUMS.txt"}, "Checksum inventory is not closed over all release assets")
        check(all(checksums[name] == assets[name]["sha256"] for name in checksums), "A release asset differs from SHA256SUMS.txt")
    runtime, files = verify_runtime(read_file(directory / descriptor["package"]["name"]), descriptor)
    verify_pe(read_file(directory / "FW-Updater.exe"))
    audit = strict_json(read_file(directory / "release-audit.json", MAX_JSON), "release-audit.json")
    check(type(audit.get("schema")) is int and audit["schema"] == 1 and audit.get("version") == tag and
          audit.get("channel") == "stable" and audit.get("runtime_commit") == descriptor["commit"] and
          audit.get("package") == descriptor["package"] and audit.get("manifest_sha256") == descriptor["manifest_sha256"], "Release audit identity differs from the stable descriptor")
    check(audit.get("manifest_entries") == len(runtime["files"]) and audit.get("package_entries") == len(files), "Release audit package counts differ")
    for name in ("stta-re.dll", "D3D.dll"):
        metadata = audit.get("dlls", {}).get(name)
        check(metadata == {"sha256": digest(files[name]), "size": len(files[name])}, f"Release audit DLL identity differs: {name}")
    symbols_name = f"Federation-War-{tag}-symbols.zip"
    if symbols_name in assets or "symbols" in audit:
        check(symbols_name in assets and audit.get("symbols") == {"name": symbols_name, **assets[symbols_name]},
              "Release audit symbols identity differs from the matching symbols asset")
    verify_source(read_file(directory / f"Federation-War-{tag}-source.zip"), descriptor, audit, source_root)
    for name in names:
        if SHAREABLE.fullmatch(name):
            members = zip_members(read_file(directory / name), name)
            safe_docs = {"README.md", "README-UPDATER.md", "PROVENANCE.md", "UPDATER-PROVENANCE.md", "INSTALL.md", "LICENSE", "NOTICE", "GO-LICENSE.txt", "GO-PATENTS.txt"}
            check(set(members) <= safe_docs | {"FW-Updater.exe"} and "FW-Updater.exe" in members, "Shareable updater ZIP has unapproved content")
            check(digest(members["FW-Updater.exe"]) == assets["FW-Updater.exe"]["sha256"], "Shareable updater ZIP contains a different executable")
        elif name == f"Federation-War-{tag}-symbols.zip":
            members = zip_members(read_file(directory / name), name)
            check(all(path.lower().endswith((".pdb", ".map", ".txt")) for path in members), "Symbols ZIP contains non-symbol content")
    return ReleaseKit(directory, tag, descriptor, audit, assets)


def atomic_write(path: Path, data: bytes, replace: bool = False) -> None:
    no_links(path)
    check(replace or not path.exists(), f"Refusing to overwrite {path.name}")
    path.parent.mkdir(parents=True, exist_ok=True)
    handle, temporary = tempfile.mkstemp(prefix=".fw-release-", dir=path.parent)
    try:
        with os.fdopen(handle, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        no_links(path)
        check(replace or not path.exists(), f"File appeared while writing {path.name}")
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def seal_directory(directory: Path, source_root: Path | None = None) -> ReleaseKit:
    kit = verify_directory(directory, False, source_root)
    data = "".join(f"{value['sha256']}  {name}\n" for name, value in sorted(kit.assets.items()) if name != "SHA256SUMS.txt").encode("ascii")
    atomic_write(kit.directory / "SHA256SUMS.txt", data, replace=True)
    return verify_directory(kit.directory, source_root=source_root)


def approved_url(address: str) -> None:
    parsed = urllib.parse.urlsplit(address)
    check(parsed.scheme == "https" and parsed.hostname in {
        "api.github.com", "uploads.github.com", "github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com"
    } and parsed.username is None and parsed.password is None and parsed.port is None and not parsed.fragment, "Unapproved GitHub download URL")


class PublicRedirects(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, response, code, message, headers, new_url):
        approved_url(new_url)
        check(request.get_method() in {"GET", "HEAD"}, "Refusing to redirect a mutating GitHub request")
        redirected = super().redirect_request(request, response, code, message, headers, new_url)
        if redirected is not None:
            redirected.remove_header("Authorization")
            redirected.remove_header("Cookie")
        return redirected


class GitHubAPI:
    def __init__(self, token: str):
        check(bool(token) and not any(c in token for c in "\r\n"), "Set GH_TOKEN or GITHUB_TOKEN for this maintainer command")
        self._token = token
        self._opener = urllib.request.build_opener(PublicRedirects())

    def request(self, method: str, address: str, body: bytes | None = None, accept: str = "application/vnd.github+json", limit: int = MAX_JSON, content_type: str = "application/json") -> bytes:
        approved_url(address)
        parsed = urllib.parse.urlsplit(address)
        check(parsed.hostname in {"api.github.com", "uploads.github.com"}, "Authenticated requests must begin at the GitHub API")
        headers = {"Authorization": "Bearer " + self._token, "Accept": accept, "X-GitHub-Api-Version": "2022-11-28", "User-Agent": "Federation-War-Release-Maintainer/1", "Content-Type": content_type}
        request = urllib.request.Request(address, data=body, headers=headers, method=method)
        try:
            with self._opener.open(request, timeout=180) as response:
                length = response.headers.get("Content-Length")
                check(length is None or int(length) <= limit, "GitHub response exceeds the allowed size")
                result = response.read(limit + 1)
                check(len(result) <= limit, "GitHub response exceeds the allowed size")
                return result
        except urllib.error.HTTPError as error:
            raise GitHubError(error.code, method, parsed.path) from None
        except urllib.error.URLError:
            raise ReleaseError("Could not connect to GitHub; no credential details were logged") from None

    def get(self, path: str):
        check(path.startswith("/repos/") and "#" not in path, "Invalid GitHub API path")
        return json.loads(self.request("GET", "https://api.github.com" + path))

    def json(self, method: str, path: str, body: dict):
        check(method in {"POST", "PATCH"} and path.startswith("/repos/"), "Invalid GitHub mutation")
        return json.loads(self.request(method, "https://api.github.com" + path, json.dumps(body).encode("utf-8")))

    def upload(self, upload_url: str, name: str, data: bytes):
        address = upload_url.split("{", 1)[0] + "?" + urllib.parse.urlencode({"name": name})
        return json.loads(self.request("POST", address, data, content_type="application/octet-stream"))

    def download_asset(self, asset: dict, limit: int = MAX_ASSET) -> bytes:
        return self.request("GET", asset["url"], accept="application/octet-stream", limit=limit)


def repository_path(repository: str) -> str:
    check(REPOSITORY.fullmatch(repository) is not None, "Invalid owner/repository")
    return "/repos/" + repository


def public_repository(api, repository: str) -> str:
    base = repository_path(repository)
    info = api.get(base)
    check(isinstance(info, dict) and info.get("private") is False and info.get("full_name", "").casefold() == repository.casefold() and
          info.get("visibility", "public") == "public", "This operation requires the specified public repository")
    return base


def list_pages(api, path: str) -> list:
    out = []
    for page in range(1, 21):
        result = api.get(path + ("&" if "?" in path else "?") + f"per_page=100&page={page}")
        check(isinstance(result, list), "Unexpected GitHub list response")
        out.extend(result)
        if len(result) < 100:
            return out
    raise ReleaseError("GitHub inventory exceeds the supported page limit")


def find_release(api, base: str, tag: str) -> dict | None:
    check(VERSION.fullmatch(tag) is not None, "Invalid stable tag")
    matches = [release for release in list_pages(api, base + "/releases") if release.get("tag_name") == tag]
    check(len(matches) <= 1, "Multiple releases have the same stable tag")
    return matches[0] if matches else None


def require_draft(release: dict, tag: str) -> None:
    check(isinstance(release, dict) and type(release.get("id")) is int and release["id"] > 0 and
          release.get("tag_name") == tag and release.get("draft") is True and release.get("prerelease") is False,
          "Refusing to alter a published, prerelease or mismatched release")
    check(isinstance(release.get("target_commitish"), str) and COMMIT.fullmatch(release["target_commitish"]) is not None, "Draft must target an explicit full commit SHA")


def tag_commit(api, base: str, tag: str) -> str | None:
    try:
        reference = api.get(base + "/git/ref/tags/" + tag)
    except GitHubError as error:
        if error.status == 404:
            return None
        raise
    obj = reference.get("object", {})
    for _ in range(8):
        if obj.get("type") == "commit":
            check(COMMIT.fullmatch(obj.get("sha", "")) is not None, "Invalid version tag commit")
            return obj["sha"]
        check(obj.get("type") == "tag" and COMMIT.fullmatch(obj.get("sha", "")) is not None, "Invalid version tag object")
        obj = api.get(base + "/git/tags/" + obj["sha"]).get("object", {})
    raise ReleaseError("Annotated version tag nesting is too deep")


def remote_assets(api, base: str, release: dict, tag: str) -> dict[str, dict]:
    out, seen = {}, set()
    for asset in list_pages(api, f"{base}/releases/{release['id']}/assets"):
        name = asset.get("name")
        check(isinstance(name, str) and allowed_asset(name, tag) and name.casefold() not in seen, "Draft contains unapproved or duplicate assets")
        check(type(asset.get("id")) is int and asset["id"] > 0 and asset.get("state") == "uploaded" and
              type(asset.get("size")) is int and 0 < asset["size"] <= MAX_ASSET, f"Incomplete draft asset: {name}")
        check(asset.get("url") == f"https://api.github.com{base}/releases/assets/{asset['id']}", f"Unexpected draft asset API URL: {name}")
        value = asset.get("digest", "")
        check(isinstance(value, str) and value.startswith("sha256:") and SHA256.fullmatch(value[7:]) is not None, f"Draft asset has no GitHub SHA-256: {name}")
        seen.add(name.casefold())
        out[name] = asset
    return out


def compare_remote_assets(assets: dict, kit: ReleaseKit, complete: bool) -> None:
    check(set(assets) <= set(kit.assets) and (not complete or set(assets) == set(kit.assets)), "Draft and local release asset inventories differ")
    for name, asset in assets.items():
        check(asset["size"] == kit.assets[name]["size"] and asset["digest"] == "sha256:" + kit.assets[name]["sha256"],
              f"Existing draft asset differs; refusing to overwrite or delete it: {name}")


def checked_remote_download(api, asset: dict) -> bytes:
    data = api.download_asset(asset, MAX_ASSET)
    check(len(data) == asset["size"] and "sha256:" + digest(data) == asset["digest"], f"Downloaded asset hash or size mismatch: {asset['name']}")
    return data


def stage_release(kit: ReleaseKit, repository: str, target_commit: str, notes: str, api) -> dict:
    check(COMMIT.fullmatch(target_commit) is not None, "Target commit must be a full lowercase SHA")
    base = public_repository(api, repository)
    check(kit.audit.get("public_repository", "").casefold() == ("https://github.com/" + repository).casefold(), "Release audit identifies a different public repository")
    check(api.get(base + "/commits/" + target_commit).get("sha") == target_commit, "Target commit does not exist in the public repository")
    release = find_release(api, base, kit.tag)
    if release is not None:
        require_draft(release, kit.tag)
        check(release["target_commitish"] == target_commit, "Existing draft targets another commit")
        compare_remote_assets(remote_assets(api, base, release, kit.tag), kit, False)
    current = tag_commit(api, base, kit.tag)
    check(current is None or current == target_commit, "Existing version tag points elsewhere; refusing to move it")
    if current is None:
        api.json("POST", base + "/git/refs", {"ref": "refs/tags/" + kit.tag, "sha": target_commit})
        check(tag_commit(api, base, kit.tag) == target_commit, "Created version tag did not resolve to the requested commit")
    if release is None:
        release = api.json("POST", base + "/releases", {"tag_name": kit.tag, "target_commitish": target_commit,
            "name": "Federation War " + kit.tag + (" — " + kit.audit["name"] if kit.audit.get("name") else ""), "body": notes, "draft": True, "prerelease": False,
            "generate_release_notes": False})
        require_draft(release, kit.tag)
    upload_url = f"https://uploads.github.com{base}/releases/{release['id']}/assets"
    check(release.get("upload_url", "").split("{", 1)[0] == upload_url, "Unexpected GitHub upload endpoint")
    assets = remote_assets(api, base, release, kit.tag)
    compare_remote_assets(assets, kit, False)
    for name in sorted(set(kit.assets) - set(assets)):
        current_release = api.get(f"{base}/releases/{release['id']}")
        require_draft(current_release, kit.tag)
        check(current_release["target_commitish"] == target_commit, "Draft target changed while staging")
        data = read_file(kit.directory / name)
        check(digest(data) == kit.assets[name]["sha256"], f"Local asset changed after validation: {name}")
        api.upload(upload_url, name, data)
    final = api.get(f"{base}/releases/{release['id']}")
    require_draft(final, kit.tag)
    check(final["target_commitish"] == target_commit, "Draft target changed while staging")
    compare_remote_assets(remote_assets(api, base, final, kit.tag), kit, True)
    return final


def download_draft(tag: str, repository: str, directory: Path, api, source_root: Path | None = None) -> ReleaseKit:
    base = public_repository(api, repository)
    release = find_release(api, base, tag)
    check(release is not None, "Stable draft not found")
    require_draft(release, tag)
    check(tag_commit(api, base, tag) == release["target_commitish"], "Draft version tag differs from its explicit target commit")
    assets = remote_assets(api, base, release, tag)
    check(required_assets(tag) <= set(assets), "Draft is missing required release assets")
    directory = Path(directory).absolute()
    no_links(directory)
    directory.mkdir(parents=True, exist_ok=True)
    for path in directory.iterdir():
        check(path.name in assets and path.is_file(), "Download directory contains unrelated content")
        check(digest(read_file(path)) == assets[path.name]["digest"][7:], "Existing local download differs from the draft")
    for name, asset in sorted(assets.items()):
        path = directory / name
        if not path.exists():
            atomic_write(path, checked_remote_download(api, asset))
    kit = verify_directory(directory, source_root=source_root)
    check(kit.audit.get("public_repository", "").casefold() == ("https://github.com/" + repository).casefold(), "Downloaded audit identifies a different public repository")
    compare_remote_assets(assets, kit, True)
    return kit


def checkout_commit(source_root: Path) -> str:
    try:
        value = subprocess.run(["git", "-C", str(source_root), "rev-parse", "HEAD"], check=True,
                               capture_output=True, text=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError) as error:
        raise ReleaseError("Publication requires the tested Git checkout at --source-root") from error
    check(COMMIT.fullmatch(value) is not None, "Invalid tested checkout commit")
    return value


def publish_draft(tag: str, repository: str, directory: Path, expected_updater: Path, api, source_root: Path | None = None) -> dict:
    check(source_root is not None, "Publication requires --source-root pointing to the tested tagged checkout")
    kit = verify_directory(directory, source_root=source_root)
    check(kit.tag == tag, "Validated directory is for a different version")
    built = read_file(expected_updater)
    verify_pe(built)
    check(digest(built) == kit.assets["FW-Updater.exe"]["sha256"], "Tested updater build differs from the draft executable")
    base = public_repository(api, repository)
    check(kit.audit.get("public_repository", "").casefold() == ("https://github.com/" + repository).casefold(), "Release audit identifies a different public repository")
    release = find_release(api, base, tag)
    check(release is not None, "Stable draft not found")
    require_draft(release, tag)
    expected_commit = checkout_commit(source_root)
    check(release["target_commitish"] == expected_commit and tag_commit(api, base, tag) == expected_commit,
          "Draft, immutable version tag and tested checkout commits differ")
    assets = remote_assets(api, base, release, tag)
    compare_remote_assets(assets, kit, True)
    for name, asset in assets.items():
        check(digest(checked_remote_download(api, asset)) == kit.assets[name]["sha256"], f"Draft asset changed since local validation: {name}")
    # Re-fetch immediately before the sole publication mutation. No published
    # release, tag or existing asset is ever overwritten or deleted.
    final = api.get(f"{base}/releases/{release['id']}")
    require_draft(final, tag)
    check(final["target_commitish"] == expected_commit, "Draft target changed during validation")
    current = remote_assets(api, base, final, tag)
    compare_remote_assets(current, kit, True)
    check({name: item["id"] for name, item in current.items()} == {name: item["id"] for name, item in assets.items()}, "Draft assets were replaced during validation")
    check(tag_commit(api, base, tag) == expected_commit, "Version tag moved during validation")
    public_repository(api, repository)
    published = api.json("PATCH", f"{base}/releases/{release['id']}", {"draft": False, "prerelease": False, "make_latest": "true"})
    check(published.get("draft") is False and published.get("prerelease") is False and published.get("tag_name") == tag,
          "GitHub did not confirm stable publication")
    return published


def main(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    subcommands = parser.add_subparsers(dest="command", required=True)
    for name in ("seal", "verify", "stage"):
        sub = subcommands.add_parser(name)
        sub.add_argument("directory", type=Path)
        sub.add_argument("--source-root", type=Path)
        if name == "stage":
            sub.add_argument("--repository", required=True)
            sub.add_argument("--target-commit", required=True)
            sub.add_argument("--notes", type=Path, default=Path(__file__).resolve().parents[1] / "RELEASE_NOTES.md")
    for name in ("download-draft", "publish-draft"):
        sub = subcommands.add_parser(name)
        sub.add_argument("tag")
        sub.add_argument("--repository", required=True)
        sub.add_argument("--directory", type=Path, required=True)
        sub.add_argument("--source-root", type=Path, required=name == "publish-draft")
        if name == "publish-draft":
            sub.add_argument("--expected-updater", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        if args.command == "seal":
            kit = seal_directory(args.directory, args.source_root)
            print(f"Sealed and verified {kit.tag}: {len(kit.assets)} release assets")
        elif args.command == "verify":
            kit = verify_directory(args.directory, source_root=args.source_root)
            print(f"Verified {kit.tag}: {len(kit.assets)} release assets")
        else:
            api = GitHubAPI(os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN") or "")
            if args.command == "stage":
                kit = verify_directory(args.directory, source_root=args.source_root)
                notes = read_file(args.notes, MAX_JSON).decode("utf-8")
                stage_release(kit, args.repository, args.target_commit, notes, api)
                print(f"Draft {kit.tag} staged and verified; it is not published")
            elif args.command == "download-draft":
                kit = download_draft(args.tag, args.repository, args.directory, api, args.source_root)
                print(f"Downloaded and verified draft {kit.tag}: {len(kit.assets)} assets")
            else:
                publish_draft(args.tag, args.repository, args.directory, args.expected_updater, api, args.source_root)
                print(f"Published public stable release {args.tag}")
    except (ReleaseError, OSError, UnicodeError) as error:
        parser.exit(1, f"Release operation stopped: {error}\n")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Offline publication checks with synthetic assets and an in-memory GitHub API.

No credentials, original game files, executable program or network connection are
used. The publication tests use a real temporary Git checkout so that the tested
source commit and immutable tag have to agree, as they do in the release job.
"""
from __future__ import annotations

import copy
import hashlib
import io
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest import mock
import urllib.parse
import zipfile

import publish_release as release


REPOSITORY = "Dottorpelli/federation-war"
TAG = "v0.1.0"
RUNTIME_COMMIT = "d" * 40
OTHER_COMMIT = "e" * 40


def encoded(value: dict) -> bytes:
    return (json.dumps(value, sort_keys=True, indent=2) + "\n").encode("utf-8")


def archive_bytes(files: dict[str, bytes]) -> bytes:
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, data in sorted(files.items()):
            archive.writestr(name, data)
    return buffer.getvalue()


def raw_name_archive(name: str) -> bytes:
    """Serialize an exact invalid name without ZipInfo normalizing it first.

    On Windows ZipInfo rewrites backslashes while writing and reading archives;
    it also truncates NUL on every OS. Patch the two name fields in a valid ZIP,
    keeping lengths, data, CRC and offsets intact, then inspect the raw headers.
    """
    wire_name = name.encode("ascii")
    data = bytearray(archive_bytes({"x" * len(wire_name): b"content"}))
    end = data.rfind(b"PK\x05\x06")
    central = struct.unpack_from("<I", data, end + 16)[0]
    local = struct.unpack_from("<I", data, central + 42)[0]
    if data[local:local + 4] != b"PK\x03\x04" or data[central:central + 4] != b"PK\x01\x02":
        raise AssertionError("Malformed test ZIP structure")
    if struct.unpack_from("<H", data, local + 26)[0] != len(wire_name) or struct.unpack_from("<H", data, central + 28)[0] != len(wire_name):
        raise AssertionError("Test ZIP name lengths changed")
    data[local + 30:local + 30 + len(wire_name)] = wire_name
    data[central + 46:central + 46 + len(wire_name)] = wire_name
    if bytes(data[local + 30:local + 30 + len(wire_name)]) != wire_name or bytes(data[central + 46:central + 46 + len(wire_name)]) != wire_name:
        raise AssertionError("Test ZIP does not contain the intended raw name")
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        if archive.infolist()[0].orig_filename != name:
            raise AssertionError("Raw ZIP name differs from the intended test case")
    return bytes(data)


def synthetic_pe(marker: int = 0) -> bytes:
    """Only a PE-format fixture: there is no executable code or entry point."""
    data = bytearray(512)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HH", data, 0x84, 0x14C, 1)
    struct.pack_into("<HH", data, 0x94, 224, 0x102)
    struct.pack_into("<H", data, 0x98, 0x10B)
    struct.pack_into("<H", data, 0x98 + 68, 2)
    data[-1] = marker
    return bytes(data)


class Fixture:
    def __init__(self, root: Path):
        self.root = root
        self.assets = root / "assets"
        self.source = root / "source"
        self.assets.mkdir()
        self.source.mkdir()
        self.runtime_files = {
            "stta-re.dll": b"synthetic runtime DLL fixture\n",
            "D3D.dll": b"synthetic proxy DLL fixture\n",
            "FederationWar/ui.ini": b"[UI]\nScale=1.5\n",
        }
        self.manifest = {
            "schema": 1, "channel": "legacy-0.3.1", "commit": RUNTIME_COMMIT,
            "files": [
                {"path": name, "sha256": release.digest(data),
                 "mode": release.payload_modes()[name.casefold()]}
                for name, data in sorted(self.runtime_files.items())
            ],
        }
        manifest_bytes = encoded(self.manifest)
        package_bytes = archive_bytes({**self.runtime_files, "fw-update.json": manifest_bytes})
        self.descriptor = {
            "schema": 1, "channel": "stable", "runtime_channel": "legacy-0.3.1",
            "version": TAG, "commit": RUNTIME_COMMIT,
            "package": {"name": f"Federation-War-{TAG}.zip",
                        "sha256": release.digest(package_bytes), "size": len(package_bytes)},
            "manifest_sha256": release.digest(manifest_bytes),
        }
        overlay = {"overlay/fw_example.h": b"// Synthetic mod source fixture.\n"}
        distribution = {"README.md": b"# Synthetic public source fixture\n",
                        "LICENSE": b"Synthetic test notice; no third-party content.\n"}
        source_inputs = {
            "schema": 1, "version": TAG, "runtime_commit": RUNTIME_COMMIT,
            "files": [self.input_entry(name, data, git_blob=True) for name, data in overlay.items()],
        }
        distribution_inputs = {
            "schema": 1, "version": TAG,
            "files": [self.input_entry(name, data) for name, data in distribution.items()],
        }
        self.audit = {
            "schema": 1, "version": TAG, "channel": "stable",
            "runtime_commit": RUNTIME_COMMIT,
            "public_repository": "https://github.com/" + REPOSITORY,
            "package": self.descriptor["package"],
            "manifest_sha256": self.descriptor["manifest_sha256"],
            "manifest_entries": len(self.manifest["files"]),
            "package_entries": len(self.runtime_files) + 1,
            "dlls": {name: {"sha256": release.digest(self.runtime_files[name]),
                            "size": len(self.runtime_files[name])}
                     for name in ("stta-re.dll", "D3D.dll")},
            "source_inputs_sha256": release.digest(encoded(source_inputs)),
            "distribution_inputs_sha256": release.digest(encoded(distribution_inputs)),
            "source_files": len(overlay), "distribution_files": len(distribution),
        }
        self.source_files = {
            **overlay, **distribution,
            "source-inputs.json": encoded(source_inputs),
            "distribution-inputs.json": encoded(distribution_inputs),
            "release.json": encoded(self.audit),
            "fw-stable.json": encoded(self.descriptor),
        }
        for name, data in self.source_files.items():
            path = self.source / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        self.write_source_archive(self.source_files)
        (self.assets / self.descriptor["package"]["name"]).write_bytes(package_bytes)
        (self.assets / "fw-stable.json").write_bytes(encoded(self.descriptor))
        (self.assets / "FW-Updater.exe").write_bytes(synthetic_pe())
        self.kit = release.seal_directory(self.assets, self.source)

    @staticmethod
    def input_entry(name: str, data: bytes, git_blob: bool = False) -> dict:
        entry = {"path": name, "sha256": release.digest(data), "size": len(data)}
        if git_blob:
            entry["git_blob"] = hashlib.sha1(
                b"blob " + str(len(data)).encode("ascii") + b"\0" + data).hexdigest()
        return entry

    def write_source_archive(self, files: dict[str, bytes]) -> None:
        name = f"Federation-War-{TAG}-source.zip"
        prefix = f"Federation-War-{TAG}-source/"
        data = archive_bytes({prefix + path: content for path, content in files.items()})
        (self.assets / name).write_bytes(data)
        self.audit["source_archive"] = {"name": name, "sha256": release.digest(data), "size": len(data)}
        (self.assets / "release-audit.json").write_bytes(encoded(self.audit))

    def rewrite_checksums(self) -> None:
        # Deliberately independent of seal_directory: a resealed outer checksum
        # must not conceal a malformed package, source archive or executable.
        entries = []
        for path in sorted(self.assets.iterdir()):
            if path.name != "SHA256SUMS.txt" and path.is_file():
                entries.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}\n")
        (self.assets / "SHA256SUMS.txt").write_text("".join(entries), encoding="ascii")

    def replace_distribution_file(self, name: str, data: bytes) -> None:
        """Reseal all hashes around a changed source file without a Git commit."""
        self.source_files[name] = data
        inventory = json.loads(self.source_files["distribution-inputs.json"])
        inventory["files"] = [entry for entry in inventory["files"] if entry["path"] != name]
        inventory["files"].append(self.input_entry(name, data))
        self.source_files["distribution-inputs.json"] = encoded(inventory)
        self.audit["distribution_files"] = len(inventory["files"])
        self.audit["distribution_inputs_sha256"] = release.digest(encoded(inventory))
        embedded = json.loads(self.source_files["release.json"])
        embedded["distribution_files"] = self.audit["distribution_files"]
        embedded["distribution_inputs_sha256"] = self.audit["distribution_inputs_sha256"]
        self.source_files["release.json"] = encoded(embedded)
        for path, content in self.source_files.items():
            target = self.source / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(content)
        self.write_source_archive(self.source_files)
        self.rewrite_checksums()

    def git_commit(self) -> str:
        def git(*args: str) -> str:
            result = subprocess.run(["git", "-C", str(self.source), *args], check=True,
                                    capture_output=True, text=True)
            return result.stdout.strip()
        git("init", "--quiet")
        git("config", "core.autocrlf", "false")
        git("add", "--all")
        git("-c", "user.name=Offline Release Test", "-c", "user.email=offline@example.invalid",
            "-c", "commit.gpgsign=false", "commit", "--quiet", "-m", "Synthetic release fixture")
        return git("rev-parse", "HEAD")


class FakeGitHub:
    """Only the GitHub operations used by the publisher; everything else fails."""
    def __init__(self, commit: str = OTHER_COMMIT):
        self.base = "/repos/" + REPOSITORY
        self.commit = commit
        self.private = False
        self.releases: list[dict] = []
        self.tags: dict[str, dict] = {}
        self.annotated: dict[str, dict] = {}
        self.assets: dict[str, dict] = {}
        self.contents: dict[int, bytes] = {}
        self.writes: list[tuple] = []
        self.gets: list[str] = []
        self.downloads: list[str] = []
        self.download_overrides: dict[str, bytes] = {}
        self.on_upload = None
        self.on_download = None
        self.next_id = 100

    def get(self, path: str):
        self.gets.append(path)
        route, _, query = path.partition("?")
        if route == self.base:
            return {"full_name": REPOSITORY, "private": self.private,
                    "visibility": "private" if self.private else "public"}
        if route == self.base + "/commits/" + self.commit:
            return {"sha": self.commit}
        if route == self.base + "/releases":
            return self.page(self.releases, query)
        if route == self.base + "/git/ref/tags/" + TAG:
            if TAG not in self.tags:
                raise release.GitHubError(404, "GET", path)
            return {"object": copy.deepcopy(self.tags[TAG])}
        if route.startswith(self.base + "/git/tags/"):
            return {"object": copy.deepcopy(self.annotated[route.rsplit("/", 1)[-1]])}
        if route == self.base + "/releases/7/assets":
            return self.page(list(self.assets.values()), query)
        if route == self.base + "/releases/7":
            return copy.deepcopy(self.target_release())
        raise AssertionError("Unexpected fake API GET: " + path)

    @staticmethod
    def page(items: list, query: str):
        values = urllib.parse.parse_qs(query)
        page = int(values.get("page", ["1"])[0])
        per_page = int(values.get("per_page", ["100"])[0])
        return copy.deepcopy(items[(page - 1) * per_page:page * per_page])

    def target_release(self) -> dict:
        return next(item for item in self.releases if item["id"] == 7)

    def json(self, method: str, path: str, body: dict):
        self.writes.append((method, path, copy.deepcopy(body)))
        if method == "POST" and path == self.base + "/git/refs":
            if TAG in self.tags:
                raise AssertionError("Publisher attempted to overwrite a version tag")
            self.tags[TAG] = {"type": "commit", "sha": body["sha"]}
            return {"object": copy.deepcopy(self.tags[TAG])}
        if method == "POST" and path == self.base + "/releases":
            value = {**body, "id": 7, "upload_url":
                     f"https://uploads.github.com{self.base}/releases/7/assets{{?name,label}}"}
            self.releases.append(value)
            return copy.deepcopy(value)
        if method == "PATCH" and path == self.base + "/releases/7":
            self.target_release().update(body)
            return copy.deepcopy(self.target_release())
        raise AssertionError("Unexpected fake API mutation: " + method + " " + path)

    def add_asset(self, name: str, data: bytes) -> dict:
        self.next_id += 1
        value = {"id": self.next_id, "name": name, "state": "uploaded", "size": len(data),
                 "digest": "sha256:" + release.digest(data),
                 "url": f"https://api.github.com{self.base}/releases/assets/{self.next_id}"}
        self.assets[name] = value
        self.contents[self.next_id] = data
        return value

    def upload(self, upload_url: str, name: str, data: bytes):
        if upload_url != f"https://uploads.github.com{self.base}/releases/7/assets":
            raise AssertionError("Unexpected upload endpoint")
        if name in self.assets:
            raise AssertionError("Publisher attempted to replace an existing asset")
        self.writes.append(("UPLOAD", name, release.digest(data)))
        result = self.add_asset(name, data)
        if self.on_upload is not None:
            self.on_upload(self, name)
        return copy.deepcopy(result)

    def download_asset(self, asset: dict, limit: int):
        self.downloads.append(asset["name"])
        data = self.download_overrides.get(asset["name"], self.contents[asset["id"]])
        if len(data) > limit:
            raise AssertionError("Test fixture exceeded the requested download limit")
        if self.on_download is not None:
            self.on_download(self, asset["name"])
        return data

    def seed(self, kit: release.ReleaseKit, with_assets: bool = True) -> None:
        self.tags[TAG] = {"type": "commit", "sha": self.commit}
        self.releases = [{"id": 7, "tag_name": TAG, "target_commitish": self.commit,
                          "draft": True, "prerelease": False,
                          "upload_url": f"https://uploads.github.com{self.base}/releases/7/assets{{?name,label}}"}]
        if with_assets:
            for name in kit.assets:
                self.add_asset(name, (kit.directory / name).read_bytes())


class ReleaseDirectoryTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.fixture = Fixture(Path(self.temp.name))

    def test_seal_verify_and_source_checkout_identity(self):
        fixture = self.fixture
        verified = release.verify_directory(fixture.assets, source_root=fixture.source)
        self.assertEqual(verified.tag, TAG)
        self.assertEqual(set(verified.assets), release.required_assets(TAG))
        original = (fixture.assets / "SHA256SUMS.txt").read_bytes()
        release.seal_directory(fixture.assets, fixture.source)
        self.assertEqual((fixture.assets / "SHA256SUMS.txt").read_bytes(), original)
        fixture.git_commit()
        release.verify_directory(fixture.assets, source_root=fixture.source)
        (fixture.source / "README.md").write_bytes(b"Uncommitted source modification\n")
        with self.assertRaisesRegex(release.ReleaseError, "tracked changes"):
            release.verify_directory(fixture.assets, source_root=fixture.source)

    def test_closed_asset_inventory_and_checksums(self):
        fixture = self.fixture
        extra = fixture.assets / "unexpected.exe"
        extra.write_bytes(b"unapproved")
        fixture.rewrite_checksums()
        with self.assertRaisesRegex(release.ReleaseError, "unapproved assets"):
            release.verify_directory(fixture.assets)
        extra.unlink()
        fixture.rewrite_checksums()
        (fixture.assets / "FW-Updater.exe").write_bytes(synthetic_pe(1))
        with self.assertRaisesRegex(release.ReleaseError, "differs from SHA256SUMS"):
            release.verify_directory(fixture.assets)
        fixture.rewrite_checksums()
        checksum_path = fixture.assets / "SHA256SUMS.txt"
        lines = checksum_path.read_text(encoding="ascii").splitlines(True)
        checksum_path.write_text("".join(lines[:-1]), encoding="ascii")
        with self.assertRaisesRegex(release.ReleaseError, "not closed"):
            release.verify_directory(fixture.assets)

    def test_source_archive_rejects_unlisted_file_despite_resealed_outer_hashes(self):
        fixture = self.fixture
        fixture.write_source_archive({**fixture.source_files, "unreviewed.txt": b"not inventoried"})
        fixture.rewrite_checksums()
        with self.assertRaisesRegex(release.ReleaseError, "unlisted content"):
            release.verify_directory(fixture.assets)

    def test_source_inventory_cannot_admit_original_game_data_by_resealing(self):
        self.fixture.replace_distribution_file("original-game/units/st_db_attr.txt", b"synthetic protected data")
        with self.assertRaisesRegex(release.ReleaseError, "unreviewed content or original game-data"):
            release.verify_directory(self.fixture.assets)

    def test_payload_preservation_and_unsupported_paths(self):
        for path, mode in (("FederationWar/ui.ini", "replace"),
                           ("FederationWar/new_unreviewed.ini", "replace"),
                           ("FederationWar/ranks/grade00_v7.ppm", "replace"),
                           ("FederationWar/ranks/grade15_v6.ppm", "replace"),
                           ("FederationWar/medals/20_Unreviewed_hd.png", "replace"),
                           ("FederationWar/medals/19_FederationParagon_hd.exe", "replace"),
                           ("StarshipTroopers.exe", "replace"),
                           ("sessione/player.sav", "replace")):
            with self.subTest(path=path, mode=mode):
                manifest = copy.deepcopy(self.fixture.manifest)
                files = dict(self.fixture.runtime_files)
                manifest["files"] = [entry for entry in manifest["files"] if entry["path"] != path]
                files[path] = b"candidate payload"
                manifest["files"].append({"path": path, "mode": mode, "sha256": release.digest(files[path])})
                manifest_bytes = encoded(manifest)
                data = archive_bytes({**files, "fw-update.json": manifest_bytes})
                descriptor = copy.deepcopy(self.fixture.descriptor)
                descriptor["package"].update(sha256=release.digest(data), size=len(data))
                descriptor["manifest_sha256"] = release.digest(manifest_bytes)
                with self.assertRaisesRegex(release.ReleaseError, "Unreviewed path"):
                    release.verify_runtime(data, descriptor)

    def test_veteran_source_exceptions_remain_narrow(self):
        self.assertTrue(release.reviewed_source_path("overlay/test_equipment_extensions_native_editor.inc", True))
        self.assertTrue(release.reviewed_source_path("updater/VERSION-CATALOG.md", False))
        for path, runtime in (("overlay/original_game.inc", True),
                              ("overlay/test_equipment_extensions_native_editor.inc", False),
                              ("updater/assets/unreviewed.png", False),
                              ("updater/FW-Updater.exe", False),
                              ("updater/VERSION-CATALOG.md", True)):
            with self.subTest(path=path, runtime=runtime):
                self.assertFalse(release.reviewed_source_path(path, runtime))

    def test_matching_symbols_metadata_is_required_after_reseal(self):
        fixture = self.fixture
        name = f"Federation-War-{TAG}-symbols.zip"
        data = archive_bytes({"stta-re.pdb": b"synthetic runtime symbols", "D3D.pdb": b"synthetic renderer symbols"})
        (fixture.assets / name).write_bytes(data)
        fixture.rewrite_checksums()
        with self.assertRaisesRegex(release.ReleaseError, "symbols identity differs"):
            release.verify_directory(fixture.assets)
        fixture.audit["symbols"] = {"name": name, "sha256": release.digest(data), "size": len(data)}
        embedded = json.loads(fixture.source_files["release.json"])
        embedded["symbols"] = dict(fixture.audit["symbols"])
        fixture.source_files["release.json"] = encoded(embedded)
        (fixture.source / "release.json").write_bytes(fixture.source_files["release.json"])
        fixture.write_source_archive(fixture.source_files)
        fixture.rewrite_checksums()
        release.verify_directory(fixture.assets, source_root=fixture.source)
        embedded["symbols"]["sha256"] = "0" * 64
        fixture.source_files["release.json"] = encoded(embedded)
        fixture.write_source_archive(fixture.source_files)
        fixture.rewrite_checksums()
        with self.assertRaisesRegex(release.ReleaseError, "Embedded source release identity differs: symbols"):
            release.verify_directory(fixture.assets)

    def test_zip_traversal_and_case_collision(self):
        for path in ("../escape.txt", "C:/escape.txt", "folder\\escape.txt", "CON.txt", "folder/../escape", "safe.txt\0/../escape"):
            with self.subTest(path=path):
                with self.assertRaises(release.ReleaseError):
                    release.zip_members(raw_name_archive(path), "malformed fixture")
        with self.assertRaisesRegex(release.ReleaseError, "Duplicate archive path"):
            release.zip_members(archive_bytes({"FILE.txt": b"one", "file.txt": b"two"}), "collision fixture")

        for path in ("folder\\escape.txt", "safe.txt\0/../escape"):
            with self.subTest(path=path, windows_normalization=True):
                data = raw_name_archive(path)
                # Exercise the actual stdlib's Windows separator branch even
                # when this offline regression suite runs on Linux.
                with mock.patch.object(zipfile.os, "sep", "\\"):
                    with zipfile.ZipFile(io.BytesIO(data)) as archive:
                        member = archive.infolist()[0]
                        self.assertEqual(member.orig_filename, path)
                        self.assertNotEqual(member.filename, path)
                    with self.assertRaises(release.ReleaseError):
                        release.zip_members(data, "Windows-normalized fixture")

    def test_wrong_updater_architecture_or_subsystem_rejected_after_reseal(self):
        for offset, value in ((0x84, 0x8664), (0x98 + 68, 3)):
            with self.subTest(offset=offset):
                data = bytearray(synthetic_pe())
                struct.pack_into("<H", data, offset, value)
                (self.fixture.assets / "FW-Updater.exe").write_bytes(data)
                self.fixture.rewrite_checksums()
                with self.assertRaisesRegex(release.ReleaseError, "Win32"):
                    release.verify_directory(self.fixture.assets)

    def test_shareable_zip_must_contain_the_same_tested_updater(self):
        fixture = self.fixture
        shareable = fixture.assets / "FW-Updater-English-v3.0.0.zip"
        shareable.write_bytes(archive_bytes({"FW-Updater.exe": synthetic_pe(), "README.md": b"Install help\n"}))
        release.seal_directory(fixture.assets, fixture.source)
        shareable.write_bytes(archive_bytes({"FW-Updater.exe": synthetic_pe(1)}))
        fixture.rewrite_checksums()
        with self.assertRaisesRegex(release.ReleaseError, "different executable"):
            release.verify_directory(fixture.assets)

    @unittest.skipUnless(os.environ.get("FW_PUBLIC_PACKAGE"), "FW_PUBLIC_PACKAGE not supplied")
    def test_actual_g816_package_matches_reviewed_source(self):
        for candidate in ("overlay/modern/unknown.cpp", "overlay/modern/nvsdk_ngx.h",
                          "overlay/shadow-lab/test_shadow_gpu.cpp", "overlay/modern/nvngx_dlss.dll"):
            self.assertFalse(release.reviewed_source_path(candidate, True))
        import subprocess
        import sys
        root = Path(__file__).resolve().parents[1]
        descriptor = release.strict_json((root / "fw-stable.json").read_bytes(), "candidate descriptor")
        metadata = release.strict_json((root / "release.json").read_bytes(), "candidate metadata")
        manifest, files = release.verify_runtime(Path(os.environ["FW_PUBLIC_PACKAGE"]).read_bytes(), descriptor)
        self.assertEqual(len(manifest["files"]), 192)
        self.assertEqual(descriptor["version"], "v0.1.14")
        self.assertEqual(metadata["updater_validation"]["version"], "3.4.0")
        self.assertTrue(metadata["renderer_default"])
        self.assertEqual({n for n in files if n.lower().endswith(".exe")}, {"FederationWar/Renderer/FW-Renderer.exe"})
        self.assertEqual({n for n in files if n.lower().endswith(".dll")}, {"stta-re.dll", "D3D.dll", "FederationWar/Renderer/nvngx_dlss.dll"})
        self.assertEqual({n:release.digest(b) for n,b in files.items() if n.startswith("FederationWar/Renderer/")}, release.G816_RENDERER)
        self.assertIn(b"world=G8.16", files["FederationWar/Renderer/FW-Renderer.exe"])
        self.assertIn("--scene-dlaa".encode("utf-16le"), files["D3D.dll"])
        self.assertIn(b"DLAA=2", files["FederationWar/visuals.ini"])
        self.assertEqual(files["SHA256.txt"].decode("ascii").splitlines(),
                         [release.digest(files[name]) + "  " + name for name in ("stta-re.dll", "D3D.dll")])
        label = "Federation War G8.16  #" + str(metadata["accepted_windows_build"])
        self.assertIn(label.encode("ascii"), files["stta-re.dll"])
        self.assertIn("StableDisplay".encode("utf-16le"), files["D3D.dll"])
        self.assertIn(b"Display | %s %s | launcher=", files["D3D.dll"])
        self.assertIn(b"Adaptive DLSS | native", files["D3D.dll"])
        self.assertIn(b"FW CROWD: shared batch heap", files["D3D.dll"])
        self.assertIn(b"480 globally", files["FederationWar/enemies.ini"])
        self.assertEqual(files["FederationWar/Renderer/NOTICE.txt"], (root / "overlay/modern/NOTICE.txt").read_bytes())
        self.assertIn(b"FW FLIGHT: type=", files["stta-re.dll"])
        self.assertIn(b"FW profile: open", files["stta-re.dll"])
        self.assertIn(b"FWSkyMarshalV1", files["stta-re.dll"])
        self.assertIn(b"FWServiceV1", files["stta-re.dll"])
        for name in ("stta-re.dll", "D3D.dll"):
            self.assertIn(b"FWModernSceneV1", files[name])
        for file in ("frame.h", "scene_pixels.h", "renderer.cpp", "ngx.cmake", "NOTICE.txt"):
            path = "overlay/modern/" + file
            self.assertTrue(release.reviewed_source_path(path, True) and (root / path).is_file())
        self.assertEqual(len(files), 193)
        self.assertEqual(manifest["commit"], metadata["runtime_commit"])
        self.assertEqual({e["path"] for e in manifest["files"] if e["mode"] == "preserve"},
                         {f"FederationWar/{name}.ini" for name in ("medals","ui","enemies","visuals")})
        with tempfile.TemporaryDirectory() as out:
            folder = Path(out)
            for script in ("build-medal-art.py","build-rank-art.py","build-module-art.py"):
                subprocess.run([sys.executable,str(root/"overlay"/script),out],check=True)
            generated = {p.relative_to(folder).as_posix():p.read_bytes() for p in (folder/"FederationWar").rglob("*") if p.is_file()}
            actual = {name: data for name,data in files.items() if name.startswith(("FederationWar/medals/","FederationWar/ranks/","FederationWar/modules/"))}
            self.assertEqual(set(generated), set(actual))
            self.assertEqual(len(actual), 168)
            for name,data in actual.items():
                self.assertEqual(generated[name], data, name)
        for name in ("stta-re.dll","D3D.dll"):
            self.assertEqual(metadata["dlls"][name], {"sha256":release.digest(files[name]),"size":len(files[name])})


class ReleaseRemoteTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.fixture = Fixture(Path(self.temp.name))

    def stage(self, api: FakeGitHub):
        return release.stage_release(self.fixture.kit, REPOSITORY, api.commit, "Offline test release notes", api)

    def publish(self, api: FakeGitHub, expected: Path | None = None):
        return release.publish_draft(TAG, REPOSITORY, self.fixture.assets,
                                     expected or self.fixture.assets / "FW-Updater.exe",
                                     api, source_root=self.fixture.source)

    def publication_api(self) -> FakeGitHub:
        api = FakeGitHub(self.fixture.git_commit())
        api.seed(self.fixture.kit)
        return api

    def test_stage_creates_only_draft_then_is_idempotent(self):
        api = FakeGitHub()
        result = self.stage(api)
        self.assertTrue(result["draft"])
        self.assertFalse(result["prerelease"])
        self.assertEqual(api.tags[TAG]["sha"], api.commit)
        self.assertEqual(set(api.assets), set(self.fixture.kit.assets))
        self.assertEqual([call[0] for call in api.writes].count("POST"), 2)
        self.assertEqual([call[0] for call in api.writes].count("UPLOAD"), len(self.fixture.kit.assets))
        initial_writes = list(api.writes)
        self.stage(api)
        self.assertEqual(api.writes, initial_writes)
        self.assertFalse(any(call[0] == "PATCH" for call in api.writes))

    def test_stage_rejects_private_published_prerelease_and_wrong_target_without_mutation(self):
        for problem in ("private", "published", "prerelease", "target"):
            with self.subTest(problem=problem):
                api = FakeGitHub()
                api.seed(self.fixture.kit)
                if problem == "private":
                    api.private = True
                elif problem == "published":
                    api.target_release()["draft"] = False
                elif problem == "prerelease":
                    api.target_release()["prerelease"] = True
                else:
                    api.target_release()["target_commitish"] = "f" * 40
                with self.assertRaises(release.ReleaseError):
                    self.stage(api)
                self.assertEqual(api.writes, [])

    def test_stage_refuses_existing_asset_mismatch_without_overwrite_or_deletion(self):
        for field, value in (("digest", "sha256:" + "0" * 64), ("size", 1)):
            with self.subTest(field=field):
                api = FakeGitHub()
                api.seed(self.fixture.kit)
                api.assets["FW-Updater.exe"][field] = value
                with self.assertRaisesRegex(release.ReleaseError, "refusing to overwrite or delete"):
                    self.stage(api)
                self.assertEqual(api.writes, [])

    def test_stage_verifies_existing_annotated_tag_and_never_moves_it(self):
        api = FakeGitHub()
        api.tags[TAG] = {"type": "tag", "sha": "a" * 40}
        api.annotated["a" * 40] = {"type": "commit", "sha": "f" * 40}
        with self.assertRaisesRegex(release.ReleaseError, "refusing to move"):
            self.stage(api)
        self.assertEqual(api.writes, [])
        api.annotated["a" * 40]["sha"] = api.commit
        self.stage(api)
        self.assertFalse(any(call[1].endswith("/git/refs") for call in api.writes if call[0] == "POST"))

    def test_stage_checks_later_release_pages(self):
        api = FakeGitHub()
        api.seed(self.fixture.kit)
        api.target_release()["draft"] = False
        api.releases[:0] = [{"id": 1000 + index, "tag_name": f"other-{index}"} for index in range(100)]
        with self.assertRaisesRegex(release.ReleaseError, "published"):
            self.stage(api)
        self.assertTrue(any("page=2" in path for path in api.gets))
        self.assertEqual(api.writes, [])

    def test_stage_stops_if_draft_is_published_during_upload(self):
        api = FakeGitHub()
        api.on_upload = lambda owner, _: owner.target_release().update(draft=False)
        with self.assertRaisesRegex(release.ReleaseError, "published"):
            self.stage(api)
        self.assertEqual([call[0] for call in api.writes].count("UPLOAD"), 1)
        self.assertFalse(any(call[0] == "PATCH" for call in api.writes))

    def test_stage_detects_asset_changed_after_local_validation(self):
        api = FakeGitHub()
        (self.fixture.assets / "FW-Updater.exe").write_bytes(synthetic_pe(1))
        with self.assertRaisesRegex(release.ReleaseError, "changed after validation"):
            self.stage(api)
        self.assertFalse(any(call[0] in {"UPLOAD", "PATCH"} for call in api.writes))

    def test_download_verifies_complete_draft_and_preserves_conflicting_local_file(self):
        api = FakeGitHub()
        api.seed(self.fixture.kit)
        destination = self.fixture.root / "download"
        verified = release.download_draft(TAG, REPOSITORY, destination, api, self.fixture.source)
        self.assertEqual(verified.assets, self.fixture.kit.assets)
        self.assertEqual(set(api.downloads), set(self.fixture.kit.assets))
        self.assertEqual(api.writes, [])
        release.download_draft(TAG, REPOSITORY, destination, api, self.fixture.source)
        self.assertEqual(len(api.downloads), len(self.fixture.kit.assets))
        protected = destination / "FW-Updater.exe"
        protected.write_bytes(b"existing unrelated local content")
        with self.assertRaisesRegex(release.ReleaseError, "Existing local download differs"):
            release.download_draft(TAG, REPOSITORY, destination, api)
        self.assertEqual(protected.read_bytes(), b"existing unrelated local content")

    def test_download_rejects_incomplete_or_corrupt_remote_assets(self):
        for problem in ("missing", "corrupt", "unknown"):
            with self.subTest(problem=problem):
                api = FakeGitHub()
                api.seed(self.fixture.kit)
                if problem == "missing":
                    del api.assets["FW-Updater.exe"]
                elif problem == "corrupt":
                    api.download_overrides["FW-Updater.exe"] = synthetic_pe(1)
                else:
                    api.add_asset("extra.exe", b"unapproved")
                with self.assertRaises(release.ReleaseError):
                    release.download_draft(TAG, REPOSITORY, self.fixture.root / problem, api)
                self.assertEqual(api.writes, [])

    def test_publish_requires_tested_checkout_and_exact_updater_before_mutation(self):
        api = self.publication_api()
        different = self.fixture.root / "different-updater.exe"
        different.write_bytes(synthetic_pe(1))
        with self.assertRaisesRegex(release.ReleaseError, "Tested updater build differs"):
            self.publish(api, different)
        with self.assertRaisesRegex(release.ReleaseError, "requires --source-root"):
            release.publish_draft(TAG, REPOSITORY, self.fixture.assets,
                                  self.fixture.assets / "FW-Updater.exe", api)
        self.assertEqual(api.writes, [])

    def test_publish_rejects_resealed_source_matching_staged_worktree_but_not_head(self):
        api = self.publication_api()
        self.fixture.replace_distribution_file("README.md", b"Changed after the tested commit\n")
        # The edited source ZIP, inventories and outer checksums all agree with
        # the edited working files. Their difference from HEAD is the blocker.
        kit = release.verify_directory(self.fixture.assets)
        subprocess.run(["git", "-C", str(self.fixture.source), "add", "--all"],
                       check=True, capture_output=True)
        self.assertEqual(release.checkout_commit(self.fixture.source), api.commit)
        api.seed(kit)
        with self.assertRaisesRegex(release.ReleaseError, "tracked changes"):
            self.publish(api)
        self.assertEqual(api.writes, [])

    def test_publish_requires_exact_tag_commit_and_complete_remote_inventory(self):
        api = self.publication_api()
        api.tags[TAG]["sha"] = OTHER_COMMIT
        with self.assertRaisesRegex(release.ReleaseError, "commits differ"):
            self.publish(api)
        self.assertEqual(api.writes, [])
        api.tags[TAG]["sha"] = api.commit
        del api.assets["FW-Updater.exe"]
        with self.assertRaisesRegex(release.ReleaseError, "inventories differ"):
            self.publish(api)
        self.assertEqual(api.writes, [])

    def test_publish_hashes_downloaded_bytes_before_only_promotion_mutation(self):
        api = self.publication_api()
        api.download_overrides["FW-Updater.exe"] = synthetic_pe(1)
        with self.assertRaisesRegex(release.ReleaseError, "Downloaded asset hash or size mismatch"):
            self.publish(api)
        self.assertEqual(api.writes, [])
        api.download_overrides.clear()
        published = self.publish(api)
        self.assertFalse(published["draft"])
        self.assertFalse(published["prerelease"])
        self.assertEqual(api.writes, [("PATCH", api.base + "/releases/7",
                                      {"draft": False, "prerelease": False, "make_latest": "true"})])

    def test_publish_rechecks_visibility_tag_draft_and_asset_identity_after_downloads(self):
        commit = self.fixture.git_commit()
        for problem in ("private", "moved_tag", "published", "replaced_asset"):
            with self.subTest(problem=problem):
                api = FakeGitHub(commit)
                api.seed(self.fixture.kit)

                def change_remote(owner, name):
                    owner.on_download = None
                    if problem == "private":
                        owner.private = True
                    elif problem == "moved_tag":
                        owner.tags[TAG]["sha"] = OTHER_COMMIT
                    elif problem == "published":
                        owner.target_release()["draft"] = False
                    else:
                        original = owner.assets[name]
                        owner.add_asset(name, owner.contents[original["id"]])

                api.on_download = change_remote
                with self.assertRaises(release.ReleaseError):
                    self.publish(api)
                self.assertEqual(api.writes, [])


if __name__ == "__main__":
    unittest.main()

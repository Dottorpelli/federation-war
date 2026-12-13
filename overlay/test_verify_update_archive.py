import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile

from verify_update_archive import PRESERVED, REQUIRED, RUNTIME, verify_archive


COMMIT = "4" * 40


def dll(machine=0x14c, flags=0x2102):
    data = bytearray(512)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3c, 128)
    data[128:132] = b"PE\0\0"
    struct.pack_into("<HH", data, 132, machine, 1)
    struct.pack_into("<HHH", data, 148, 224, flags, 0x10b)
    return bytes(data) + b"FWModernSceneV1"


class ArchiveTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.archive = Path(temp.name) / "game.zip"
        self.staged = Path(temp.name) / "fw-update.json"
        self.files = {name: dll() if name in RUNTIME else b"settings\n" for name in REQUIRED}

    def write(self, payload=None, mode_override=None, zip_manifest=None):
        manifest = {"schema": 1, "channel": "legacy-0.3.1", "commit": COMMIT, "files": []}
        for name, data in self.files.items():
            mode = "preserve" if name in PRESERVED else "replace"
            manifest["files"].append({"path": name, "mode": (mode_override or {}).get(name, mode),
                                      "sha256": hashlib.sha256(data).hexdigest()})
        self.staged.write_bytes(json.dumps(manifest).encode())
        with zipfile.ZipFile(self.archive, "w") as archive:
            archive.writestr("FederationWar/", b"")
            archive.writestr("fw-update.json", self.staged.read_bytes() if zip_manifest is None else zip_manifest)
            for name, data in (self.files if payload is None else payload).items():
                archive.writestr(name, data)

    def verify(self, commit=COMMIT):
        return verify_archive(self.archive, self.staged, commit)

    def test_complete_compressed_update(self):
        self.write()
        self.assertEqual(self.verify(), len(self.files))

    def test_damaged_or_extra_file(self):
        for changed in ({"stta-re.dll": b"corrupt"}, {"extra": b"x"}):
            with self.subTest(changed=list(changed)):
                self.write(self.files | changed)
                with self.assertRaises(ValueError):
                    self.verify()

    def test_dropped_or_overwritten_player_settings(self):
        self.write(mode_override={"FederationWar/visuals.ini": "replace"})
        with self.assertRaisesRegex(ValueError, "Wrong install mode"):
            self.verify()
        del self.files["FederationWar/visuals.ini"]
        self.write()
        with self.assertRaisesRegex(ValueError, "Missing required file"):
            self.verify()

    def test_mismatched_build_identity(self):
        self.write()
        with self.assertRaisesRegex(ValueError, "private build"):
            self.verify("5" * 40)
        self.write(zip_manifest=b"{}")
        with self.assertRaisesRegex(ValueError, "archived manifest differs"):
            self.verify()

    def test_unmodified_engine_dll_cannot_replace_the_mod(self):
        for name in RUNTIME:
            with self.subTest(dll=name):
                self.files[name] = dll().removesuffix(b"FWModernSceneV1")
                self.write()
                with self.assertRaisesRegex(ValueError, "Missing renderer bridge"):
                    self.verify()
                self.files[name] = dll()

    def test_wrong_architecture_exe_or_truncated_dll(self):
        for data in (dll(machine=0x8664), dll(flags=0x102), dll()[:220]):
            with self.subTest(signature=data[132:134], length=len(data)):
                self.files["D3D.dll"] = data
                self.write()
                with self.assertRaisesRegex(ValueError, "PE32 DLL"):
                    self.verify()


if __name__ == "__main__":
    unittest.main()

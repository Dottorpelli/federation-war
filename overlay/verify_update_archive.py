"""Verify the exact private-channel ZIP against the manifest produced from the build."""
import hashlib
import json
from pathlib import Path
import stat
import struct
import sys
import zipfile


PRESERVED = {f"FederationWar/{name}.ini" for name in ("medals", "ui", "enemies", "visuals")}
RUNTIME = {"stta-re.dll", "D3D.dll"}
REQUIRED = PRESERVED | RUNTIME | {"FederationWar/ranks.ini", "FederationWar/progression.ini"}
MAX_BYTES = 512 << 20


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_dll(data, name):
    """Check the Win32 PE headers without loading the game DLL into the build process."""
    require(len(data) >= 64 and data[:2] == b"MZ", f"Missing DOS header in {name}")
    offset = struct.unpack_from("<I", data, 0x3c)[0]
    require(64 <= offset <= len(data) - 24 and data[offset:offset+4] == b"PE\0\0",
            f"Missing PE header in {name}")
    machine, sections = struct.unpack_from("<HH", data, offset + 4)
    optional, flags = struct.unpack_from("<HH", data, offset + 20)
    require(machine == 0x14c and 1 <= sections <= 96 and optional >= 96
            and offset + 24 + optional + sections * 40 <= len(data)
            and flags & 0x2002 == 0x2002 and data[offset+24:offset+26] == b"\x0b\x01",
            f"Expected an executable x86 PE32 DLL in {name}")


def verify_archive(path, staged_manifest, commit):
    # The publisher has already inspected the staged paths. Requiring its exact
    # manifest here ties the compressed output to those files and their bytes.
    manifest_bytes = staged_manifest.read_bytes()
    manifest = json.loads(manifest_bytes)
    require(manifest["commit"] == commit and manifest["channel"] == "legacy-0.3.1"
            and type(manifest["schema"]) is int and manifest["schema"] == 1,
            "The staged manifest does not describe this private build")
    files = {entry["path"]: entry for entry in manifest["files"]}
    require(len(files) == len(manifest["files"]) and REQUIRED <= files.keys(),
            "Missing required file or duplicate path in the staged manifest")
    require("fw-update.json" not in files, "Manifest cannot list itself")
    expected = files.keys() | {"fw-update.json"}
    require(0 < path.stat().st_size <= MAX_BYTES, "Invalid archive size")
    with zipfile.ZipFile(path) as archive:
        infos = archive.infolist()
        require(len(infos) <= 2048 and sum(entry.file_size for entry in infos) <= MAX_BYTES,
                "Archive exceeds the entry or expanded size limit")
        members = {}
        for entry in infos:
            raw = entry.orig_filename
            require(raw == entry.filename and "\\" not in raw, f"Noncanonical archive name: {raw!r}")
            if entry.is_dir():
                # Compress-Archive may include explicit entries for parent directories.
                require(any(name.startswith(raw) for name in expected), f"Unexpected directory: {raw}")
                continue
            require(raw not in members and stat.S_IFMT(entry.external_attr >> 16) in (0, stat.S_IFREG),
                    f"Duplicate or nonregular archive member: {raw}")
            members[raw] = entry
        require(members.keys() == expected, "The ZIP has missing or unlisted payload files")
        require(archive.read("fw-update.json") == manifest_bytes, "The archived manifest differs from staging")
        for name, metadata in files.items():
            mode = "preserve" if name in PRESERVED else "replace"
            require(metadata["mode"] == mode, f"Wrong install mode for {name}")
            data = archive.read(members[name])
            require(hashlib.sha256(data).hexdigest() == metadata["sha256"], f"Checksum mismatch: {name}")
            if name in RUNTIME:
                verify_dll(data, name)
                require(b"FWModernSceneV1" in data, f"Missing renderer bridge in {name}")
    return len(files)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit("Usage: verify_update_archive.py UPDATE.zip STAGED-MANIFEST COMMIT")
    count = verify_archive(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
    print(f"Verified the private Windows update for {sys.argv[3]} ({count} payload files).")

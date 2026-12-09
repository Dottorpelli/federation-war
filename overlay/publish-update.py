"""Assemble the explicit legacy update payload and its integrity manifest.
No source checkout, original game files, saves or player-specific files.
"""
import hashlib, json, os, shutil, sys
from pathlib import Path, PurePosixPath
package=Path(sys.argv[1]).resolve()
commit=sys.argv[2]
if len(commit)!=40 or any(c not in "0123456789abcdef" for c in commit):
    raise SystemExit("Invalid commit SHA")
def validate(path):
    p=PurePosixPath(path)
    parts=path.split("/")
    if not path or len(path)>220 or p.is_absolute() or any(
        not x or x in (".","..") or x.endswith((".", " ")) or
        any(c in x for c in '\\:<>"|?*\x00\r\n') for x in parts):
        raise SystemExit("Invalid payload path: "+path)
    if parts[0].lower() in (".fw-updater",".git","platoons","sessione","portraits","sttafix-backup"):
        raise SystemExit("Protected payload path: "+path)
    last=parts[-1].lower()
    if last.endswith((".plt",".sav",".fw")) or last in (
        "launcher.ini","restta.ini","starshiptroopers.orig.exe","starshiptroopers.exe",
        "restta.exe","fw-engine.exe","launch.exe","fw-updater.exe",
        "d3d_orig.dll","d3d.dll.original","stta-d3d-image.bin"):
        raise SystemExit("Protected or incompatible file: "+path)
    for x in parts:
        stem=x.split(".")[0].upper()
        if stem in {"CON","PRN","AUX","NUL","CONIN$","CONOUT$"} or (
            len(stem)==4 and stem[:3] in ("COM","LPT") and stem[3].isdigit()):
            raise SystemExit("Reserved Windows name: "+path)
overlay=Path(__file__).resolve().parent/"update-files"
if overlay.exists():
    for src in sorted(overlay.rglob("*")):
        if src.is_symlink(): raise SystemExit("Symlink in update-files")
        if not src.is_file(): continue
        rel=src.relative_to(overlay).as_posix()
        if rel=="README.md": continue
        validate(rel)
        if rel.lower() in {"stta-re.dll","d3d.dll","fw-update.json","sha256.txt"}:
            raise SystemExit("Reserved generated file: "+rel)
        dst=package/rel
        dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src,dst)
entries=[]
seen=set()
for src in sorted(package.rglob("*")):
    if src.is_symlink(): raise SystemExit("Symlink in payload")
    if not src.is_file(): continue
    rel=src.relative_to(package).as_posix()
    validate(rel)
    key=rel.casefold()
    if key in seen: raise SystemExit("Case-insensitive duplicate: "+rel)
    seen.add(key)
    if key=="fw-update.json": raise SystemExit("Unexpected pre-existing manifest")
    mode="preserve" if key in {
        "federationwar/medals.ini", "federationwar/ui.ini", "federationwar/enemies.ini",
        "federationwar/visuals.ini"} else "replace"
    # Owner explicitly requested the new rank bonuses and mission XP setting. Replace progression.ini
    # (backup by updater) rather than silently preserving the old 100 XP.
    entries.append({"path":rel,"sha256":hashlib.sha256(src.read_bytes()).hexdigest(),"mode":mode})
if "stta-re.dll" not in seen: raise SystemExit("DLL missing")
if "d3d.dll" not in seen: raise SystemExit("Visual renderer DLL missing")
manifest={"schema":1,"channel":"legacy-0.3.1","commit":commit,"files":entries}
(package/"fw-update.json").write_text(json.dumps(manifest,indent=2)+"\n",encoding="utf-8")
print("FW update manifest:",len(entries),"files")


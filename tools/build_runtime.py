#!/usr/bin/env python3
"""Verify and build the public cumulative Federation War source snapshot."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import subprocess
import sys

UPSTREAM_URL = "https://github.com/maluramichael/re-stta.git"
UPSTREAM_COMMIT = "4de6dc5cdf23a97ae2becd38c508d2681d1135b1"
RUNTIME_COMMIT = "d295b9d114abe1832a5a3ba4f666b14dffd342c1"
RUNTIME_BUILD = 164
TESTS = (
    'fw_contact_shadow_tests',
    'fw_visual_lighting_tests',
    'fw_frame_telemetry_tests',
    'fw_operation_registry_tests',
    'fw_final_arsenal_tests',
    'fw_command_tests',
    'fw_modules_tests',
    'fw_arsenal_upgrade_tests',
    'fw_doctrine_tests',
    'fw_extra_medals_tests',
    'fw_medal_profile_tests',
    'fw_equipment_extensions_ui_tests',
    'fw_equipment_extensions_tests',
    'fw_equipment_extensions_save_tests',
    'fw_comm_support_tests',
    'fw_comm_support_native_tests',
    'fw_harness_upgrade_tests',
    'fw_harness_upgrade_native_tests',
    're_tests',
    'fw_career_tests',
    'fw_service_tests',
    'fw_service_record_tests',
    'fw_hud_scale_tests',
    'fw_hive_pressure_tests',
    'fw_visual_texture_tests',
    'fw_visual_geometry_tests',
    'fw_visual_terrain_tests',
    'fw_hud_detail_tests',
    'fw_hud_text_tests',
    'fw_hud_text_gdi_tests',
    'fw_platoon_core_tests',
    'fw_platoon_save_tests',
    'fw_platoon_native_tests',
    'fw_platoon_campaign_tests',
    'fw_platoon_formation_tests',
    'fw_platoon_ui_tests',
    'fw_platoon_ui_render_tests',
    'fw_platoon_debrief_tests',
    'fw_platoon_native_debrief_tests',
    'fw_equipment_core_tests',
    'fw_equipment_save_tests',
    'fw_equipment_runtime_tests',
    'fw_equipment_campaign_tests',
    'fw_equipment_ui_tests',
    'fw_equipment_frame_tests',
    'fw_equipment_native_ui_tests',
    'fw_equipment_native_editor_tests',
    'fw_briefing_selection_tests',
    'fw_ammo_capacity_tests',
    'fw_ammo_capacity_native_tests',
    'fw_mission_shortcuts_tests',
    'fw_attack_move_tests',
    'fw_enemy_ai_tests',
    'fw_reach_native_tests',
    'fw_crowd_neighbour_tests',
    'fw_crowd_render_tests',
    'fw_crowd_pathfinding_tests',
    'fw_career_equipment_tests',
    'fw_crowd_spawn_tests',
    'fw_target_transfer_tests',
    'fw_hud_rank_density_tests',
    'fw_hud_icon_density_tests',
    'fw_ui_density_tests',
)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def run(*arguments: str, cwd: Path | None = None) -> None:
    subprocess.run(list(arguments), cwd=cwd, check=True)


def output(*arguments: str, cwd: Path | None = None) -> str:
    return subprocess.check_output(list(arguments), cwd=cwd, text=True).strip()


def verify_inputs(root: Path) -> dict:
    manifest = json.loads((root / "source-inputs.json").read_text(encoding="utf-8"))
    if manifest["runtime_commit"] != RUNTIME_COMMIT or manifest["upstream_commit"] != UPSTREAM_COMMIT:
        raise ValueError("Source identity does not match this cumulative build helper")
    seen = set()
    for item in manifest["files"]:
        relative = PurePosixPath(item["path"])
        if relative.is_absolute() or ".." in relative.parts or relative.parts[0] != "overlay":
            raise ValueError("Invalid source-input path")
        if item["path"] in seen:
            raise ValueError("Duplicate source-input path")
        seen.add(item["path"])
        path = root.joinpath(*relative.parts)
        if path.is_symlink():
            raise ValueError(f"Linked source input: {relative}")
        data = path.read_bytes()
        git_blob = hashlib.sha1(b"blob " + str(len(data)).encode("ascii") + b"\0" + data).hexdigest()
        if len(data) != item["size"] or sha256(data) != item["sha256"] or git_blob != item["git_blob"]:
            raise ValueError(f"Source input changed: {relative}")
    actual = {p.relative_to(root).as_posix() for p in (root / "overlay").rglob("*") if p.is_file()
              and "__pycache__" not in p.parts}
    if actual != seen:
        raise ValueError("Overlay contains unrecorded or missing source inputs")
    return manifest


def mark_upstream_changes(upstream: Path) -> list[str]:
    changed = output("git", "diff", "--name-only", "--diff-filter=M", cwd=upstream).splitlines()
    notice = ("Modified by Federation War contributors for the cumulative mod runtime "
              + RUNTIME_COMMIT + ". See FEDERATION-WAR-CHANGES.txt and NOTICE.\n")
    for relative in changed:
        path = upstream / relative
        if path.suffix in {".cpp", ".h", ".c", ".hpp"}:
            prefix = "// "
        elif path.name == "CMakeLists.txt" or path.suffix == ".cmake":
            prefix = "# "
        else:
            raise ValueError(f"Review notice syntax for modified upstream file: {relative}")
        data = path.read_bytes()
        path.write_bytes((prefix + notice).encode("utf-8") + data)
    (upstream / "FEDERATION-WAR-CHANGES.txt").write_text(
        "Federation War modifications\nRuntime revision: " + RUNTIME_COMMIT
        + "\nUpstream base: " + UPSTREAM_COMMIT
        + "\n\nThe following upstream files were modified by the cumulative overlay.\n"
        + "Existing attribution is retained; source-code terms are Apache-2.0.\n\n"
        + "\n".join(changed) + "\n", encoding="utf-8")
    return changed


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True, help="New output/work directory")
    parser.add_argument("--upstream-base", type=Path, help="Use an existing local upstream clone as clone source")
    parser.add_argument("--prepare-only", action="store_true", help="Prepare source without a Windows build")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    manifest = verify_inputs(root)
    work = args.work.resolve()
    if work.exists() and any(work.iterdir()):
        raise ValueError("Work directory must be new or empty")
    if not args.prepare_only and os.name != "nt":
        raise ValueError("DLLs and extracted native assembly tests require Windows/Visual Studio Win32")
    if not args.prepare_only:
        import PIL
        if PIL.__version__ != "11.3.0":
            raise ValueError("Install Pillow==11.3.0 before building the artwork")
    work.mkdir(parents=True, exist_ok=True)
    upstream = work / "upstream"
    source = str(args.upstream_base.resolve()) if args.upstream_base else UPSTREAM_URL
    run("git", "clone", "--no-checkout", "--no-hardlinks", source, str(upstream))
    # Keep the exact pinned text bytes even when Windows Git defaults to CRLF.
    run("git", "config", "core.autocrlf", "false", cwd=upstream)
    run("git", "config", "core.eol", "lf", cwd=upstream)
    run("git", "checkout", "--detach", UPSTREAM_COMMIT, cwd=upstream)
    for name in ("LICENSE", "NOTICE"):
        if sha256((upstream / name).read_bytes()) != manifest["upstream_notices"][name]:
            raise ValueError(f"Pinned upstream {name} has unexpected bytes")
    # The menu label must match the captured build, even on a different CI run.
    subprocess.run([sys.executable, str(root / "overlay" / "apply.py"), str(upstream)],
                   env={**os.environ, "GITHUB_RUN_NUMBER": str(RUNTIME_BUILD)}, cwd=root, check=True)
    changed = mark_upstream_changes(upstream)
    report = {
        "runtime_commit": RUNTIME_COMMIT, "upstream_commit": UPSTREAM_COMMIT,
        "source_inputs_sha256": sha256((root / "source-inputs.json").read_bytes()),
        "modified_upstream_files": changed, "preparation_completed": True,
        "windows_build_completed": False, "interactive_gameplay_tested": False,
    }
    if not args.prepare_only:
        for script in ("build-medal-art.py", "build-rank-art.py", "build-module-art.py"):
            run(sys.executable, str(root / "overlay" / script), str(work / "artwork"), cwd=root)
        run("cmake", "-S", str(upstream), "-B", str(work / "build"),
            "-G", "Visual Studio 17 2022", "-A", "Win32")
        run("cmake", "--build", str(work / "build"), "--config", "Release",
            "--target", "stta_re", "d3d", *TESTS, "--parallel", "4")
        run("cmake", "--build", str(work / "build"), "--config", "Release", "--target",
            "crowd_spawn", "crowd_neighbour", "crowd_path", "crowd_batch", "crowd_targets", "crowd_lock",
            "--parallel", "4")
        run("ctest", "--test-dir", str(work / "build/tests/crowd"), "-C", "Release",
            "--output-on-failure", "--no-tests=error")
        for target in TESTS:
            run(str(work / "build" / "Release" / (target + ".exe")), cwd=root)
        report["windows_build_completed"] = True
        report["passed_test_programs"] = list(TESTS)
        report["rebuilt_dlls"] = {
            name: {"sha256": sha256((work / "build" / "Release" / name).read_bytes()),
                   "size": (work / "build" / "Release" / name).stat().st_size}
            for name in ("stta-re.dll", "D3D.dll")
        }
    (work / "build-validation.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("Prepared cumulative source" if args.prepare_only else f"Built both DLLs and passed all {len(TESTS)} test programs")
    print("Work directory:", work)


if __name__ == "__main__":
    main()

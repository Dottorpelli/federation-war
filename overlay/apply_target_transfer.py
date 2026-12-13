"""Keep a reassigned native follow order alive after a target handoff.

re-stta 0.3.2 yields on a full destination and retains pending orders. Its
0x33a callback may also reuse the same order for a child. In that case the
new order must start moving even if the previous source still has members.
The fixture uses the production functions with a modeled receiver boundary.
"""
from pathlib import Path
from typing import Callable


def _function(text: str, address: str) -> str:
    begin = f"// FUNCTION: STTA 0x{address}\n"
    end = f"\nRE_HOOK(0x{address},"
    if text.count(begin) != 1 or text.count(end) != 1:
        raise RuntimeError(f"Target transfer: ambiguous native function {address}")
    return text[text.index(begin):text.index(end)]


def _helper(text: str, signature: str) -> str:
    if text.count(signature) != 1:
        raise RuntimeError(f"Target transfer: changed native helper {signature}")
    start = text.index(signature)
    return text[start:text.index("\n}\n", start) + 2]


def apply_target_transfer(root: Path, change: Callable[[str, str, str], None]) -> None:
    root = Path(root)
    here = Path(__file__).resolve().parent
    notify_path = "src/re/game/text_43.cpp"
    follow_path = "src/re/game/text_43_w151.cpp"
    notify_source = (root / notify_path).read_text(encoding="utf-8")
    notify = _function(notify_source, "43f190")
    if notify.count("if (at<int>(p, 0x98) >= before) break;") != 1:
        raise RuntimeError("Target transfer: expected the 0.3.2 bounded drain")

    native = (root / follow_path).read_text(encoding="utf-8")
    original = _function(native, "437790")
    old_call = "                    if (targets_notify_43f190(t, e) != 0) {"
    new_call = """                    const int pending = targets_notify_43f190(t, e);
                    // ABWEICHUNG: 0x33a can reuse this keyed order for a child.
                    // Preserve that new destination and start its own movement phase.
                    if (at<void*>(node, 0x1c) != t) {
                        at<int>(p, 0xf8) = 1;
                        return;
                    }
                    if (pending != 0) {"""
    if original.count(old_call) != 1:
        raise RuntimeError("Target transfer: native follow completion changed")
    change(follow_path, original, original.replace(old_call, new_call, 1))

    follow_source = (root / follow_path).read_text(encoding="utf-8")
    follow = _function(follow_source, "437790")
    if follow.count(new_call) != 1:
        raise RuntimeError("Target transfer: reassignment guard was not applied")
    pieces = [_function(notify_source, address) for address in ("43edf0", "43ee40")]
    pieces += [_helper(follow_source, signature) for signature in (
        "float* fptr(void* p, int offset) {",
        "void delta_from_obj(void* p, int off, void* t, int toff) {",
    )]
    pieces += [notify, follow]
    extract = "// Generated from corrected production source; no legacy defective body.\n"
    extract += "\n\n".join(pieces) + "\n"
    (root / "fw_target_transfer_extract.h").write_text(extract, encoding="utf-8", newline="\n")
    (root / "fw_target_transfer_tests.cpp").write_bytes((here / "test_target_transfer.cpp").read_bytes())
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_target_transfer_tests" in text:
        raise RuntimeError("Target transfer tests already installed")
    cmake.write_text(text + """
# Corrected native AI handoff: bounded rejection, pending order and normal transfer.
add_executable(fw_target_transfer_tests fw_target_transfer_tests.cpp)
target_compile_features(fw_target_transfer_tests PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(fw_target_transfer_tests PRIVATE /W4 /WX)
endif()
""", encoding="utf-8", newline="\n")

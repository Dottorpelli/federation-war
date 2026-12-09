"""Yield a native AI target handoff when its receiver cannot accept a member.

The destination retains its native twenty-entry array and the existing 0x337
receiver. A rejected transfer leaves the source count unchanged; retrying it in
the same synchronous drain cannot make progress. Keep the pending memberships
and let the owning follow order resume on a later simulation update.

The fixture extracts only the corrected production functions. Engine message
dispatch is a reviewed boundary model, not an execution of the defective loop.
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
    native = (root / notify_path).read_text(encoding="utf-8")
    original = _function(native, "43f190")
    old_loop = """    while (at<int>(p, 0x98) > 0) {
        void* t = send_11a_49ad60(at<int>(p, 0x48));
        if (t && at<int>(t, 0xcc)) {
            input_dispatch(at<int>(t, 0xcc), 0x337, q, nullptr);
        } else {
            array_remove_43ee40(p, at<int>(p, 0x44 + at<int>(p, 0x98) * 4));
        }
    }"""
    new_loop = """    while (at<int>(p, 0x98) > 0) {
        const int pending_before = at<int>(p, 0x98);
        void* t = send_11a_49ad60(at<int>(p, 0x48));
        if (t && at<int>(t, 0xcc)) {
            input_dispatch(at<int>(t, 0xcc), 0x337, q, nullptr);
        } else {
            array_remove_43ee40(p, at<int>(p, 0x44 + at<int>(p, 0x98) * 4));
        }
        // ABWEICHUNG: a full native destination rejects 0x337 without removing
        // the source member. Yield unless the callback actually reduced work.
        if (at<int>(p, 0x98) >= pending_before) return at<int>(p, 0x98);
    }"""
    if original.count(old_loop) != 1:
        raise RuntimeError("Target transfer: native notification drain changed")
    change(notify_path, original, original.replace(old_loop, new_loop, 1))

    native = (root / follow_path).read_text(encoding="utf-8")
    original = _function(native, "437790")
    old_call = """                    targets_notify_43f190(t, e);
                    list_delete_wrapped_4392a0(node);"""
    new_call = """                    const int pending = targets_notify_43f190(t, e);
                    // ABWEICHUNG: 0x33a can reuse this keyed order for a child.
                    // Preserve that new destination and start its own movement phase.
                    if (at<void*>(node, 0x1c) != t) {
                        at<int>(p, 0xf8) = 1;
                        return;
                    }
                    if (pending != 0) {
                        // ABWEICHUNG: this order coordinates the remaining source
                        // members even when its own actor already moved. A successful
                        // 0x337 may reset that actor to phase 1; keep this phase complete.
                        at<int>(p, 0xf8) = 4;
                        return;
                    }
                    list_delete_wrapped_4392a0(node);"""
    if original.count(old_call) != 1:
        raise RuntimeError("Target transfer: native follow completion changed")
    change(follow_path, original, original.replace(old_call, new_call, 1))

    notify_source = (root / notify_path).read_text(encoding="utf-8")
    follow_source = (root / follow_path).read_text(encoding="utf-8")
    notify = _function(notify_source, "43f190")
    follow = _function(follow_source, "437790")
    if notify.count(new_loop) != 1 or follow.count(new_call) != 1:
        raise RuntimeError("Target transfer: production corrections were not applied")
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

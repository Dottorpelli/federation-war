"""Exercise the actual native vertex-batch ownership and capacity paths.

Run after apply_crowd_stability. The test compiles the current production C++
functions with native Win32 pointer layouts. Only COM, heap and list endpoints
are controlled fixtures; no renderer algorithm is duplicated by the test.
"""
import hashlib
from pathlib import Path
import shutil


_CURRENT_SELECTION = """    // Terrain (256/768) and model (1000/3000) batches share this free list.
    // Keep undersized entries owned and available for their original users.
    for (uint32_t candidate = list_first_10015fd0()(free_list); candidate;
         candidate = list_next_10015ea0()(u32(free_list), p32(candidate))) {
        uint8_t* cached = reinterpret_cast<uint8_t*>(p32(candidate));
        if (at<uint32_t>(cached, 0xc) >= count && at<uint32_t>(cached, 0x1c) >= n) {
            b = cached;
            break;
        }
    }
    if (b) {
"""
_SINGLE_PROBE_LOCK = """        if (vertex_buffer_lock_10009280(b, 0) != 0) {
            list_unlink_10015f00()(reinterpret_cast<uint32_t*>(b));
        } else {
            // Still linked to its owner; a later acquisition can retry the lock.
            static unsigned failed_cached_lock = 0;
            fw_crowd_batch_event("cached-batch-lock-failed-retained", failed_cached_lock, count, n,
                                 g_vertex_buffer_count());
            b = nullptr;
        }
    }
"""
_RETRY_SELECTION = """    // Terrain (256/768) and model (1000/3000) batches share this free list.
    // Probe at most four compatible cached buffers without waiting. A busy
    // first candidate must not force a new allocation if another is ready.
    // Undersized entries remain owned and are never passed to Lock.
    unsigned attempts = 0;
    for (uint32_t candidate = list_first_10015fd0()(free_list); candidate && attempts < 4u;
         candidate = list_next_10015ea0()(u32(free_list), p32(candidate))) {
        uint8_t* cached = reinterpret_cast<uint8_t*>(p32(candidate));
        if (at<uint32_t>(cached, 0xc) < count || at<uint32_t>(cached, 0x1c) < n)
            continue;
        ++attempts;
        if (vertex_buffer_lock_10009280(cached, 0) != 0) {
            // Never advance the iterator after unlinking its current entry.
            list_unlink_10015f00()(reinterpret_cast<uint32_t*>(cached));
            b = cached;
            break;
        }
        // Failed candidate is still on the owner's list and can be retried
        // by a later acquisition. Its mapped CPU pointers were cleared.
        static unsigned failed_cached_lock = 0;
        fw_crowd_batch_event("cached-batch-lock-failed-retained", failed_cached_lock, count, n,
                             g_vertex_buffer_count());
    }
"""
_PREVIOUS_SELECTION = """    if (list_is_empty_10015ff0()(free_list) == 0) {
        b = reinterpret_cast<uint8_t*>(p32(list_first_10015fd0()(free_list)));
"""
# Literal production function in runtime a87b64d09eb9047e00c50b367da7381a8cda2c65.
# This reference diagnoses the unsafe capacity contract without writing past a
# buffer: it asks the actual old allocator for 1000/3000 and observes 256/768.
_PREVIOUS_SHA256 = "c8f980755cfc93a1c05f16a42fa8530883faee184ab5560485a12b802cfe7f72"
# 0.3.2 installs this guard itself. Keep the upstream function verbatim in
# the native test and reconstruct only the pinned pre-fix comparison below.
_CURRENT_FAN_GUARD = """             // ABWEICHUNG (#3989): Platz für alle 3*(ecx-2) Indizes des Fächers (ecx >= 3), das Original prüft nur ecx.
        lea edx, [ecx + ecx * 2 - 6]
        cmp edx, eax
        jbe l_1000c514"""
_PREVIOUS_FAN_GUARD = """        cmp ecx, eax
        jbe l_1000c514"""
_PREVIOUS_CLIPPED_SHA256 = "49b5fd314e39d0703360c841f6903bb8662dd3175475fb2496d0b6f2f62467bc"


def _function(source: str, signature: str, address: str) -> str:
    if source.count(signature) != 1:
        raise RuntimeError(f"Crowd render: source function changed: {signature}")
    start = source.index(signature)
    return source[start:source.index(f"\nD3D_HOOK({address},", start)]


def _plain_function(source: str, signature: str) -> str:
    if source.count(signature) != 1:
        raise RuntimeError(f"Crowd render: source function changed: {signature}")
    start = source.index(signature)
    return source[start:source.index("\n}\n", start) + 2]


def apply_crowd_render_tests(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    source = (root / "src/d3d/game/d3d_08.cpp").read_text(encoding="utf-8")
    triangles = (root / "src/d3d/game/d3d_0b.cpp").read_text(encoding="utf-8")
    acquire = _function(source, "uint8_t* __cdecl node_acquire_vertex_batch_10009950(", "0x10009950")
    if acquire.count(_RETRY_SELECTION) != 1:
        raise RuntimeError("Crowd render: bounded cached-lock retries are not installed")
    single_probe = acquire.replace(_RETRY_SELECTION, _CURRENT_SELECTION + _SINGLE_PROBE_LOCK, 1)
    if single_probe.count(_CURRENT_SELECTION) != 1:
        raise RuntimeError("Crowd render: capacity-aware historical reference differs")
    previous = single_probe.replace(_CURRENT_SELECTION, _PREVIOUS_SELECTION, 1)
    if hashlib.sha256(previous.encode("utf-8")).hexdigest() != _PREVIOUS_SHA256:
        raise RuntimeError("Crowd render: previous-reference function no longer matches runtime a87b64d")
    previous = previous.replace("node_acquire_vertex_batch_10009950(", "previous_node_acquire_vertex_batch_10009950(", 1)
    clipped = _plain_function(triangles, "__declspec(naked) uint32_t __cdecl asm_1000c410(")
    if clipped.count(_CURRENT_FAN_GUARD) != 1:
        raise RuntimeError("Crowd render: complete clipped-fan guard is not installed")
    previous_clipped = clipped.replace(_CURRENT_FAN_GUARD, _PREVIOUS_FAN_GUARD, 1)
    if hashlib.sha256(previous_clipped.encode("utf-8")).hexdigest() != _PREVIOUS_CLIPPED_SHA256:
        raise RuntimeError("Crowd render: previous clipped-fan reference changed from runtime a87b64d")
    previous_clipped = previous_clipped.replace("asm_1000c410(", "previous_clipped_triangle(", 1)
    clipped = clipped.replace("asm_1000c410(", "native_clipped_triangle(", 1)
    uncut = _plain_function(triangles, "__declspec(naked) uint32_t __cdecl asm_1000bec0(")
    uncut = uncut.replace("asm_1000bec0(", "native_cached_triangle(", 1)
    signatures = (
        ("uint32_t __cdecl vertex_buffer_release_10009160(", "0x10009160"),
        ("int __cdecl vertex_buffer_unlock_100092e0(", "0x100092e0"),
        ("int __cdecl vertex_buffer_lock_10009280(", "0x10009280"),
        ("uint32_t __cdecl vertex_buffer_create_100090f0(", "0x100090f0"),
        ("int __cdecl object_free_with_buffer2c_100088f0(", "0x100088f0"),
        ("uint8_t* __cdecl vertex_batch_create_100091d0(", "0x100091d0"),
    )
    generated = "// Generated verbatim from current production functions. Do not edit.\nnamespace {\n"
    for signature, address in signatures:
        generated += _function(source, signature, address) + "\n\n"
    generated += acquire + "\n\n// Exact pre-fix a87b64d function; only its symbol is renamed.\n" + previous
    generated += "\n\n" + _plain_function(source, "uint8_t* batch_with_room(")
    generated += "\n\n" + _plain_function(source, "uint32_t fan_indices(")
    generated += "\n\n// Complete native x87 triangle paths; only function symbols are renamed.\n"
    generated += uncut + "\n\n" + clipped + "\n\n" + previous_clipped
    generated += "\n}  // namespace\n"
    (root / "fw_crowd_render_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    shutil.copyfile(here / "test_crowd_render.cpp", root / "fw_crowd_render_tests.cpp")
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_crowd_render_tests" in text:
        raise RuntimeError("Crowd render tests already installed")
    cmake.write_text(text + """
# Actual native pointer/COM layout; no portable substitute is registered.
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    add_executable(fw_crowd_render_tests fw_crowd_render_tests.cpp)
    target_compile_features(fw_crowd_render_tests PRIVATE cxx_std_17)
    target_compile_options(fw_crowd_render_tests PRIVATE /W4 /WX)
endif()
""", encoding="utf-8", newline="\n")

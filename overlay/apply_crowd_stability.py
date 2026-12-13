"""Federation War diagnostics and batch reuse on top of re-stta 0.3.2 (#3989).

Keep each batch layout and grow only its shared rendering heap.
Unit-record exhaustion is diagnosed, not made recoverable: its callers do not
all accept a failed creation. No original faulty path is executed by this tool.
"""
from pathlib import Path
from typing import Callable


def apply_crowd_stability(root: Path, change: Callable[[str, str, str], None]) -> None:
    path = "src/re/game/text_w23_2.cpp"
    change(path, '#include "re.h"', '''#include "re.h"

namespace {
void __cdecl fw_crowd_neighbour_limit(const void* context) {
    // At most 35 messages per process: first four, then powers of two.
    static unsigned hits = 0;
    if (hits == 0xffffffffu) return;
    ++hits;
    if (hits > 4 && (hits & (hits - 1)) != 0) return;
    const auto* words = static_cast<const uint32_t*>(context);
    const auto* capacity = reinterpret_cast<const uint32_t*>(words[2]);
    re::log("FW CROWD: neighbour-list-full hits=%u count=%u capacity=%u\\n",
            hits, words[3], *capacity);
}
}  // namespace
''')
    # 0.3.2 already checks count >= capacity before storing. Instrument only
    # the rejected branch, keeping its x87 predicate, hit flags and store.
    change(path, '''        mov esi, dword ptr [eax + 0x8]
        cmp edx, dword ptr [esi]
        jae L_497b57''', '''        mov esi, dword ptr [eax + 0x8]
        cmp edx, dword ptr [esi]
        jb L_fw497b_store
        push eax
        call fw_crowd_neighbour_limit
        add esp, 0x4
        jmp L_497b57
    L_fw497b_store:''')

    path = "src/re/game/text_49.cpp"
    change(path, '#include "re.h"', '''#include "re.h"

namespace {
void __cdecl fw_crowd_unit_pool_empty(const void* manager) {
    // Diagnostic only. Some native creation callers dereference a zero result,
    // so silently returning nullptr here would merely move the failure.
    const auto* bytes = static_cast<const uint8_t*>(manager);
    const unsigned capacity = *reinterpret_cast<const uint32_t*>(bytes + 0x90);
    re::log("FW CROWD: unit-pool-empty capacity=%u; native creation cannot recover; "
            "preserve stta-re.log and btlog.log\\n", capacity);
}
}  // namespace
''')
    change(path, '''        test esi, esi
        jnz L_497537
        mov dword ptr [esp + 0x10], 0x0''', '''        test esi, esi
        jnz L_497537
        // ABWEICHUNG: persist the exhausted resource in the flushed RE log.
        push ebp
        call fw_crowd_unit_pool_empty
        add esp, 0x4
        mov dword ptr [esp + 0x10], 0x0''')

    driver = "src/d3d/game/d3d_04.cpp"
    budget = "fw_crowd_budget.h"
    (root / "src/d3d/game" / budget).write_bytes((Path(__file__).parent / budget).read_bytes())
    change(driver, '#include "../hook.h"', '#include "../hook.h"\n#include "fw_crowd_budget.h"')
    change(driver, r"""    const uint32_t driver_size = static_cast<uint32_t>(unit * 3 + overhead * 4 + 0x387520);
    const uint32_t driver_mem = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(mem_alloc_10016440()(driver_size)));
    at<uint32_t>(ctx, 0x108) =
        heap_create_10016460()(driver_mem, driver_size, str(0x10028270));  // "SPPDD3D_DriverBlock"
    const uint32_t blocks[3][3] = {{0x927c0, 0x10028258, 0x10c},           // "SPPDD3D_GeneralBlock"
                                   {0x186a0, 0x1002823c, 0x110},           // "SPPDD3D_TextureNamesBlock"
                                   {0x2dc6c0, 0x10028224, 0x114}};         // "SPPDD3D_TextureBlock"
    for (const auto& b : blocks) {
        const uint32_t size = static_cast<uint32_t>(heap_overhead_10016830()()) + b[0];
        const uint32_t alloc_size = static_cast<uint32_t>(heap_overhead_10016830()()) + b[0];
        const uint32_t mem = heap_alloc_10016510()(at<uint32_t>(ctx, 0x108), alloc_size);
        at<uint32_t>(ctx, static_cast<int>(b[2])) = heap_create_10016460()(mem, size, str(b[1]));
    }
    g_driver_heap_10038304() = at<uint32_t>(ctx, 0x108);
    if (at<uint32_t>(ctx, 0x108) == 0) {
        driver_log_error_10002ac0()(str(0x100281b8), 0x1e8480);  // "Failed to allocate the %d bytes o..."
        return -1;
    }
""", r"""    const auto fw_pool=fw031::crowd_budget::reserve(
        static_cast<uint32_t>(unit * 3 + overhead * 4 + 0x387520),mem_alloc_10016440());
    g_driver_heap_10038304()=0;
    if(!fw_pool.memory) {
        driver_log_error_10002ac0()(str(0x100281b8),fw_pool.bytes);
        return -1;
    }
    const auto fw_base=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(fw_pool.memory));
    const auto fw_root=heap_create_10016460()(fw_base,fw_pool.bytes,str(0x10028270));
    // Build privately. The display-create caller also calls release after
    // failed initialization, so publish no partial heap or list on failure.
    const auto fw_abort=[&]() {
        mem_free_10016450()(fw_pool.memory);
        d3d::log("FW CROWD: driver heap setup failed bytes=%u\n",fw_pool.bytes);
        return -1;
    };
    if(!fw_root) return fw_abort();
    const uint32_t blocks[3][2]={{0x927c0,0x10028258},{0x186a0,0x1002823c},
                                 {fw_pool.shared,0x10028224}};
    uint32_t fw_children[3]{};
    for(int i=0;i<3;++i) {
        const auto size=static_cast<uint32_t>(overhead)+blocks[i][0];
        const auto mem=heap_alloc_10016510()(fw_root,size);
        if(!mem) return fw_abort();
        fw_children[i]=heap_create_10016460()(mem,size,str(blocks[i][1]));
        if(!fw_children[i]) return fw_abort();
    }
    at<uint32_t>(ctx,0x108)=fw_root;
    at<uint32_t>(ctx,0x10c)=fw_children[0];
    at<uint32_t>(ctx,0x110)=fw_children[1];
    at<uint32_t>(ctx,0x114)=fw_children[2];
    g_driver_heap_10038304()=fw_root;
    d3d::log("FW CROWD: shared batch heap=%u driver=%u\n",fw_pool.shared,fw_pool.bytes);
""")
    # A failed driver allocation precedes the first list initialization.
    release = "    purge_textures_100032d0()(obj);"
    change(driver, release, "    if (!at<uint32_t>(ctx,0x108) && !at<uint32_t>(ctx,0x128)) return 1;\n" + release)

    path = "src/d3d/game/d3d_08.cpp"
    change(path, '#include "../hook.h"', '''#include "../hook.h"

namespace {
void fw_crowd_batch_event(const char* event, unsigned& hits, uint32_t vertices,
                          uint32_t indices, int buffers) {
    if (hits == 0xffffffffu) return;
    ++hits;
    if (hits <= 4 || (hits & (hits - 1)) == 0)
        d3d::log("FW CROWD: %s hits=%u vertices=%u indices=%u live-vb=%d\\n",
                 event, hits, vertices, indices, buffers);
}
}  // namespace
''')
    # Separate driver errors from index and header allocation failures.
    change(path, '''    if (hr < 0) return 0;
    ++g_vertex_buffer_count();''', r'''    if (hr < 0 || !out) {
        static unsigned failures=0;
        if(failures!=0xffffffffu && (++failures<=4 || (failures & (failures-1))==0))
            d3d::log("FW CROWD: vertex-create-failed hits=%u hr=0x%08x vertices=%u live-vb=%d\n",
                     failures,static_cast<unsigned>(hr),count,g_vertex_buffer_count());
        return 0;
    }
    ++g_vertex_buffer_count();''')
    for test, event in (("if (!idx) {\n        vertex_buffer_release_10009160(p32(vb));","batch-indices-full"),
                        ("if (!b) {\n        heap_free_10016620()(idx);","batch-header-full")):
        condition, cleanup = test.split("\n")
        change(path, test, condition + '''
        static unsigned failed=0;
        fw_crowd_batch_event("''' + event + '''",failed,count,n,g_vertex_buffer_count());
''' + cleanup)
    change(path, '''    if (hr < 0) {
        *data = 0;
        return 0;
    }
    at<uint32_t>(p, 0x18) = at<uint32_t>(p, 0x10) * at<uint32_t>(p, 0x8) + *data;''', '''    if (hr < 0) {
        // ABWEICHUNG: invalidate both CPU pointers on a failed mapping.
        *data = 0;
        at<uint32_t>(p, 0x18) = 0;
        static unsigned failures = 0;
        if (failures != 0xffffffffu) {
            ++failures;
            if (failures <= 4 || (failures & (failures - 1)) == 0)
                d3d::log("FW CROWD: vertex-lock-failed hits=%u hr=0x%08x wait=%d\\n",
                         failures, static_cast<unsigned>(hr), wait);
        }
        return 0;
    }
    at<uint32_t>(p, 0x18) = at<uint32_t>(p, 0x10) * at<uint32_t>(p, 0x8) + *data;''')
    # 0.3.2 releases a failed fresh allocation. FW also retains every busy
    # cached buffer and probes only compatible entries before allocating.
    change(path, '''    // ABWEICHUNG (#3989): Das Original (0x10009995, 0x100099e3) ignoriert, dass sich der frische Puffer nicht sperren
    // ließ, und schreibt hinein. Batch freigeben, 0: batch_with_room leert dann und versucht es noch einmal.
    auto locked = [](uint8_t* fresh) -> uint8_t* {
        if (!fresh || vertex_buffer_lock_10009280(fresh, 1) != 0) return fresh;
        vertex_buffer_release_10009160(at<void*>(fresh, 0x28));
        object_free_with_buffer2c_100088f0(0, fresh);
        return nullptr;
    };
    uint8_t* b;
    if (list_is_empty_10015ff0()(p32(u32(at<uint8_t*>(at<uint8_t*>(node, 0x14), 0x3c)) + 0x120)) == 0) {
        uint32_t* free_list = p32(u32(at<uint8_t*>(at<uint8_t*>(node, 0x14), 0x3c)) + 0x120);
        b = reinterpret_cast<uint8_t*>(p32(list_first_10015fd0()(free_list)));
        list_unlink_10015f00()(reinterpret_cast<uint32_t*>(b));
        if (vertex_buffer_lock_10009280(b, 0) == 0) {
            b = locked(vertex_batch_create_100091d0(at<uint8_t*>(at<uint8_t*>(node, 0x14), 0x3c), count, n));
        }
    } else {
        b = locked(vertex_batch_create_100091d0(at<uint8_t*>(at<uint8_t*>(node, 0x14), 0x3c), count, n));
    }
    if (!b) return nullptr;
    uint32_t old = at<uint32_t>(node, 0x10);''', '''    // ABWEICHUNG: retain ownership of an unavailable cached batch and publish only a
    // successfully mapped replacement. Failure leaves the current node intact.
    uint8_t* owner = at<uint8_t*>(at<uint8_t*>(node, 0x14), 0x3c);
    uint32_t* free_list = &at<uint32_t>(owner, 0x120);
    uint8_t* b = nullptr;
    // Terrain (256/768) and model (1000/3000) batches share this free list.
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
    if (!b) {
        b = vertex_batch_create_100091d0(owner, count, n);
        if (!b) {
            static unsigned failed_create = 0;
            fw_crowd_batch_event("batch-create-failed", failed_create, count, n, g_vertex_buffer_count());
            return nullptr;
        }
        if (vertex_buffer_lock_10009280(b, 1) == 0) {
            static unsigned failed_lock = 0;
            fw_crowd_batch_event("fresh-batch-lock-failed", failed_lock, count, n, g_vertex_buffer_count());
            // This fresh batch was never linked or mapped. Match the native
            // allocator/release pair for its COM buffer, indices and record.
            vertex_buffer_release_10009160(at<void*>(b, 0x28));
            object_free_with_buffer2c_100088f0(0, b);
            return nullptr;
        }
    }
    uint32_t old = at<uint32_t>(node, 0x10);''')

    # Keep the upstream fan guards in both C++ and the clipped x87 path.
    # Widen only the C++ multiplication so a large count cannot wrap.
    change(path, 'const uint32_t indices = n >= 3 ? 3 * (n - 2) : n;',
           'const uint64_t indices = n >= 3 ? 3ull * (n - 2) : n;')

    # Keep useful symbols for this exact binary without changing Release
    # optimization. The workflow retains them separately from the game payload.
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as out:
        out.write('''
if(MSVC)
    target_compile_options(stta_re PRIVATE /Zi)
    target_compile_options(d3d PRIVATE /Zi)
    target_link_options(stta_re PRIVATE /DEBUG /OPT:REF /OPT:ICF)
    target_link_options(d3d PRIVATE /DEBUG /OPT:REF /OPT:ICF)
endif()
''')

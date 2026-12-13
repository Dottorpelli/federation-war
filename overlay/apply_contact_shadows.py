"""Add bounded terrain contact shadows to the existing native visibility pass."""
from pathlib import Path


def apply_contact_shadows(root, change):
    here=Path(__file__).resolve().parent
    for name in ("fw_contact_shadow_rules.h","fw_contact_shadows.h","fw_projected_shadow.h",
                 "fw_live_shadow_map.h","fw_model_shadow_receivers.h","fw_model_shadow_bridge.h",
                 "fw_terrain_gpu_queue.h","fw_native_terrain_gpu.h"):
        (root/"src/re/game"/name).write_text(
            (here/name).read_text(encoding="utf-8"),encoding="utf-8",newline="\n")
    for name in ("fw_shadow_map_reference.h","fw_shadow_batch.h","fw_shadow_gpu_batch.h",
                 "fw_shared_shadow_scene.h","fw_shared_shadow_fixtures.h"):
        (root/"src/re/game"/name).write_bytes((here/"shadow-lab"/name).read_bytes())
    (root/"src/re/game/fw_shadow_scene_wire.h").write_bytes(
        (here/"shadow-lab/fw_shadow_scene_wire.h").read_bytes())
    (root/"src/re/game/fw_shadow_scene_capture.h").write_bytes(
        (here/"fw_shadow_scene_capture.h").read_bytes())
    file="src/re/game/text_54.cpp"
    change(file,'#include "fw_visual_geometry.h"',
           '#include "fw_visual_geometry.h"\n#include "fw_contact_shadows.h"\n#include "fw_shadow_scene_capture.h"')
    # 0x540ce0 has already verified the native camera plane queries.
    # Only the actual mission world and native visible root objects opt in.
    change(file,'''    if (at<DevQueryFn>(dev, 0x78)(info) != 1) return;
    uint8_t* list = scene + 0x28;''',
           '''    if (at<DevQueryFn>(dev, 0x78)(info) != 1) return;
    fw031::contact_shadows::Pass fw_shadow_pass(scene,reinterpret_cast<void*>(g_data_5c69ec),
                                                dev,g_flag_5ad10c==1);
    fw031::shadow_scene::Pass fw_scene_capture(scene,dev,
        reinterpret_cast<const float*>(g_matrix_8628a0),g_flag_5ad10c==1,info,planes);
    fw_shadow_pass.submit_structures(info,planes,
        [](uint8_t* world,float* point) {
            return grid_tri_height_544540(world,point)!=0;
        },
        [](fw031::contact_shadows::Point world,fw031::contact_shadows::Point& view) {
            return fw031::contact_shadows::affine_point(
                reinterpret_cast<const float*>(g_matrix_8628a0),world,view);
        });
    fw_shadow_pass.prepare_receiver_structures();
    fw031::contact_shadows::mesh_map::Caster mesh_caster;
    uint8_t* list = scene + 0x28;''')
    change(file,'''            at<uint32_t>(o, 0xc) |= 0x8000;
            fn_540eb0(o, arg, mask);''',
           '''            at<uint32_t>(o, 0xc) |= 0x8000;
            fw_shadow_pass.begin_root();
            // Keep visibility and the native model draw unchanged. The
            // contact footprint uses only the existing root sphere and
            // native terrain height; no entity or collision fields change.
            if(fw_shadow_pass.active()&&g_spw_types&&fw031::contact_shadows::eligible(
                at<uint32_t>(o,0x14),at<uint32_t>(o,0xc),at<int>(o,0xa4)==0,
                at<uint8_t*>(o,0xdc)==scene)) {
                const auto type=at<uint32_t>(o,0x14);
                auto* const record=g_spw_types+type*0x60u;
                if(at<uint32_t>(record,0x20)&&at<uint32_t>(record,0x24)) {
                    using namespace fw031::contact_shadows;
                    const Point centre{g_dat_5c6b80,g_dat_5c6b84,g_dat_5c6b88};
                    const float origin_z=at<float>(o,0x20),radius=at<float>(o,0xcc);
                    Lights lights;
                    PosePoints pose;
                    {
                        LightCapture capture(o,lights,fw_shadow_pass.directional_enabled());
                        PoseCapture posed(o,pose,lights,fw_shadow_pass.reserve_pose());
                        mesh_map::Capture mesh_capture(o,mesh_caster,fw_shadow_pass.mesh_budget(),
                            fw_shadow_pass.reserve_mesh(radius));
                        fn_540eb0(o,arg,mask);
                    }
                    fw_shadow_pass.submit(centre,origin_z,radius,lights,pose,mesh_caster,
                        [](uint8_t* world,float* point) {
                            return grid_tri_height_544540(world,point)!=0;
                        },
                        [](Point world,Point& view) {
                            const float p[3]{world.x,world.y,world.z};
                            float v[3]{};
                            vec3_transform(reinterpret_cast<const float*>(g_matrix_8628a0),p,v);
                            view={v[0],v[1],v[2]};
                            return fw031::contact_shadows::finite(view);
                        });
                    continue; // the original model draw already ran exactly once
                }
            }
            fn_540eb0(o, arg, mask);''')
    # All native dynamic model calls already returned. Finish only the
    # owned terrain-mask batch; never retain a pose into another frame.
    change(file,'''    }
}
RE_HOOK(0x540ce0, objects_frustum_cull_540ce0, "a1 ec 69 5c 00 81 ec 6c 08 00 00");''',
           '''    }
    fw_shadow_pass.finish_dynamic(
        [](fw031::contact_shadows::Point world,fw031::contact_shadows::Point& view) {
            const float p[3]{world.x,world.y,world.z};
            float v[3]{};
            vec3_transform(reinterpret_cast<const float*>(g_matrix_8628a0),p,v);
            view={v[0],v[1],v[2]};
            return fw031::contact_shadows::finite(view);
        });
    fw_shadow_pass.finish_self_warm();
    fw_shadow_pass.finish_shared_scene();
}
RE_HOOK(0x540ce0, objects_frustum_cull_540ce0, "a1 ec 69 5c 00 81 ec 6c 08 00 00");''')
    # Copy only the final native local-light list. The original lighting
    # selection and child traversal remain unchanged; no second query.
    change(file,'''    uint8_t* const children = obj + 0xac;
    for (uint8_t* c = static_cast<uint8_t*>(list_first(children)); c && at<int>(c, 0xa8) == -1;''',
           '''    fw031::contact_shadows::capture_native_lights(obj,lst,g_data_5be674);
    fw031::shadow_scene::Pass::lights(obj,lst,g_data_5be674);
    uint8_t* const children = obj + 0xac;
    for (uint8_t* c = static_cast<uint8_t*>(list_first(children)); c && at<int>(c, 0xa8) == -1;''')
    # The geometry adapter is installed before this patch. Capture the
    # actual selected draw surface and pose, never an extra hierarchy walk.
    change(file,'''        reinterpret_cast<Fn>(at<uint32_t>(g_ctx_5c4f48, 0xf4))(g_data_5c69ec, fw_surface, top + 0x20, mat, p4,''',
           '''        fw031::contact_shadows::capture_native_pose(obj,fw_surface,
            reinterpret_cast<const float*>(top+0x20),reinterpret_cast<const float*>(g_matrix_8628a0));
        const auto fw_captured_points=fw031::contact_shadows::capture_native_mesh(obj,fw_surface,
            reinterpret_cast<const float*>(top+0x20),reinterpret_cast<const float*>(g_matrix_8628a0),
            reinterpret_cast<void*>(g_data_5c69ec));
        fw031::shadow_scene::Pass::capture(fw_surface,reinterpret_cast<const float*>(top+0x20));
        auto fw_light_probe_scope=fw031::contact_shadows::Pass::probe(fw_surface);
        auto fw_receiver_scope=fw031::contact_shadows::Pass::receiver(fw_surface,
            reinterpret_cast<const float*>(top+0x20),reinterpret_cast<const float*>(g_matrix_8628a0),
            fw_captured_points);
        reinterpret_cast<Fn>(at<uint32_t>(g_ctx_5c4f48, 0xf4))(g_data_5c69ec, fw_surface, top + 0x20, mat, p4,''')
    (root/"fw_contact_shadow_tests.cpp").write_text(
        (here/"test_contact_shadows.cpp").read_text(encoding="utf-8"),
        encoding="utf-8",newline="\n")
    with (root/"CMakeLists.txt").open("a",encoding="utf-8") as file:
        file.write("\nadd_executable(fw_contact_shadow_tests fw_contact_shadow_tests.cpp)\n"
                   "target_include_directories(fw_contact_shadow_tests PRIVATE src/re/game)\n"
                   "target_compile_features(fw_contact_shadow_tests PRIVATE cxx_std_20)\n"
                   "if(MSVC)\n    target_compile_options(fw_contact_shadow_tests PRIVATE /W4 /WX)\nendif()\n")

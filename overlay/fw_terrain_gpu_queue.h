#pragma once
#include "fw_live_shadow_map.h"
#include "fw_shadow_batch.h"
#include <ranges>

namespace fw031::contact_shadows::terrain_gpu {
namespace batch=fw031::shadow_lab::batch;
namespace mesh=fw031::contact_shadows::mesh_map;
inline constexpr unsigned min_jobs=8;
// Dispatch against known job sizes before packing the GPU vertices.
// A post-pack visit threshold used to discard completed batches and run
// the same projection a second time on the CPU.
inline constexpr std::size_t min_probes=4096,min_triangles=4096;
// Shared by the real terrain batch and optional model prefetch. Only a
// terrain pass advances the cooldown, so extra queries or warm jobs cannot
// cause an in-pass retry. No wait and no stale readback is carried forward.
class ReadbackPolicy {
public:
    static constexpr unsigned cooldown_passes=24,timeout_limit=3;
    bool available() const noexcept {return !disabled_&&!cooldown_;}
    bool ready_for_warm() const noexcept {return available()&&terrain_ok_;}
    bool begin_pass() noexcept {
        if(cooldown_) --cooldown_;
        return available();
    }
    void timeout() noexcept {
        if(!available()) return;
        terrain_ok_=false;
        if(++timeouts_>=timeout_limit) disable();
        else cooldown_=cooldown_passes+1u;
    }
    bool success() noexcept {
        if(!available()) return false;
        // A warm submission is only permitted after a validated terrain
        // result, so the first success (or recovery) is always terrain.
        const bool recovered=timeouts_!=0;
        timeouts_=0;terrain_ok_=true;
        return recovered;
    }
    void disable() noexcept {disabled_=true;terrain_ok_=false;cooldown_=0;}
    bool disabled() const noexcept {return disabled_;}
    unsigned timeouts() const noexcept {return timeouts_;}
private:
    unsigned cooldown_=0,timeouts_=0;
    bool disabled_=false,terrain_ok_=false;
};
struct Job {
    mesh::Caster caster;
    mesh::PreparedPatch work;
    Footprint contact,fallback;
    Point centre{};
    float radius=0;
    bool directed=false,posed=false;
};
class Queue {
public:
    bool room() const noexcept {
        return jobs.size()<batch::layer_cap&&triangles_<lab_cap()&&probes_<batch::probe_cap;
    }
    bool push(const mesh::Caster& caster,mesh::PreparedPatch& work,const Footprint& contact,
              const Footprint& fallback,Point centre,float radius,bool directed,bool posed) noexcept {
        if(!room()||!caster.complete||caster.triangles.empty()||
           caster.triangles.size()>lab_cap()-triangles_||
           work.patch.samples.empty()||work.patch.samples.size()>batch::probe_cap-probes_||
           work.side!=mesh::dynamic_side||work.radius!=1u) return false;
        try {
            Job job;
            job.caster.triangles=caster.triangles;job.caster.cache_tag=caster.cache_tag;
            job.contact=contact;job.fallback=fallback;job.centre=centre;job.radius=radius;
            job.directed=directed;job.posed=posed;
            // Do not move the caller's prepared samples until the allocation
            // and triangle copy have succeeded (CPU retry on failure).
            jobs.push_back(std::move(job));
            jobs.back().work=std::move(work);
            triangles_+=caster.triangles.size();probes_+=jobs.back().work.patch.samples.size();
            return true;
        } catch(...) {return false;}
    }
    bool prefer_gpu() const noexcept {
        return jobs.size()>=min_jobs&&(probes_>=min_probes||triangles_>=min_triangles);
    }
    bool pack(std::uint64_t visit_limit,batch::Prepared& output) const {
        if(jobs.size()<min_jobs||!visit_limit) return false;
        // A terrain probe is only a forwarded position. Project the
        // sampled patch directly instead of materializing a second array
        // with zero normals and per-job allocations.
        constexpr auto to_probe=[](const mesh::Sample& s) {
            return batch::Probe{mesh::convert(s.p),{},false};
        };
        using Samples=std::span<const mesh::Sample>;
        using Probes=decltype(std::views::transform(Samples{},to_probe));
        struct View {
            mesh::lab::Volume volume;
            std::span<const mesh::lab::Triangle> triangles;
            Probes probes;
        };
        std::vector<View> views;
        views.reserve(jobs.size());
        for(const auto& job:jobs)
            views.push_back({job.work.volume,job.caster.triangles,
                std::views::transform(Samples{job.work.patch.samples},to_probe)});
        return batch::prepare_items<View>(views,mesh::dynamic_side,{1,.02},visit_limit,output,
                                          mesh::root_visit_cap);
    }
    std::size_t probes() const noexcept {return probes_;}
    void clear() noexcept {jobs.clear();triangles_=probes_=0;}
    std::vector<Job> jobs;
private:
    static constexpr std::size_t lab_cap() noexcept {return mesh::lab::max_triangles;}
    std::size_t triangles_=0,probes_=0;
};

inline bool valid_results(std::span<const batch::Result> results,std::size_t expected) noexcept {
    if(results.size()!=expected) return false;
    for(const auto r:results)
        if(!std::isfinite(r.lit)||r.lit<0.f||r.lit>1.f||
           (r.inside!=0.f&&r.inside!=1.f)) return false;
    return true;
}
inline bool finish_gpu(Job& job,mesh::Budget& budget,std::span<const batch::Result> results,
                       mesh::Patch& output) {
    if(!valid_results(results,job.work.patch.samples.size())) return false;
    return mesh::finish_patch(job.work,budget,[&](std::size_t i,mesh::lab::Vec3) {
        return mesh::lab::Visibility{results[i].inside==1.f,results[i].lit};
    },output);
}
} // namespace fw031::contact_shadows::terrain_gpu

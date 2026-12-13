#pragma once
#include "fw_frame_telemetry_rules.h"
#include "fw_hud_scale.h"

namespace fw031::frame_telemetry {

struct Clock {
    std::uint64_t frequency=0;
    bool enabled=false;
};
inline const Clock& clock_settings() {
    static const Clock value=[] {
        Clock c;
        char path[MAX_PATH]{};
        const DWORD length=GetFullPathNameA("FederationWar\\visuals.ini",MAX_PATH,path,nullptr);
        if(!length||length>=MAX_PATH||
           GetPrivateProfileIntA("Performance","FrameTelemetry",1,path)==0) return c;
        LARGE_INTEGER frequency{};
        if(!QueryPerformanceFrequency(&frequency)||frequency.QuadPart<=0) return c;
        c.frequency=static_cast<std::uint64_t>(frequency.QuadPart);
        if(c.frequency>1000000000000ull) return c;
        c.enabled=true;
        const auto requested=GetPrivateProfileIntA("Visuals","Enabled",0,path);
        re::log("FW PERF v1: session samples=240 requested_visuals=%u",
                static_cast<unsigned>(requested!=0));
        return c;
    }();
    return value;
}
inline bool counter(std::uint64_t& ticks) noexcept {
    LARGE_INTEGER value{};
    if(!QueryPerformanceCounter(&value)||value.QuadPart<0) return false;
    ticks=static_cast<std::uint64_t>(value.QuadPart);
    return true;
}
inline void log_summary(const char* metric,bool hud,const Summary& s) {
    re::log("FW PERF v1: %s hud=%u n=240 min_us=%u mean_us=%u p50_us=%u p95_us=%u p99_us=%u max_us=%u over_16667=%u over_33333=%u over_100000=%u",
        metric,static_cast<unsigned>(hud),static_cast<unsigned>(s.minimum),static_cast<unsigned>(s.mean),
        static_cast<unsigned>(s.p50),static_cast<unsigned>(s.p95),static_cast<unsigned>(s.p99),
        static_cast<unsigned>(s.maximum),s.over_16ms,s.over_33ms,s.over_100ms);
}
inline FrameIntervals& frame_intervals() {static FrameIntervals value;return value;}
inline ContextWindow& view_durations() {static ContextWindow value;return value;}

// At native frame-statistics entry, before the original timing/profiling
// work. These are elapsed frame-to-frame wall-clock intervals, not the
// native rounded/clamped simulation timestep or GPU presentation timestamps.
inline void observe_frame() {
    const auto& clock=clock_settings();
    if(!clock.enabled) return;
    auto& intervals=frame_intervals();
    std::uint64_t ticks=0;
    if(!counter(ticks)) {intervals.reset();return;}
    const bool hud=hud_active();
    Summary s{};
    if(intervals.observe(ticks,clock.frequency,hud,s)) log_summary("frame",hud,s);
}

// Measure only the native view traversal/callback phase. RAII records all
// normal exits, including the native early returns. GPU completion can be
// asynchronous; this is elapsed CPU-side phase time, not GPU busy time.
class ViewScope {
public:
    ViewScope() {
        const auto& clock=clock_settings();
        if(!clock.enabled) return;
        hud_=hud_active();
        valid_=counter(begin_);
        if(!valid_) view_durations().reset();
    }
    ~ViewScope() {
        if(!valid_) return;
        auto& window=view_durations();
        std::uint64_t end=0;
        std::uint32_t us=0;
        if(hud_!=hud_active()||!counter(end)||
           !duration_us(begin_,end,clock_settings().frequency,us)) {
            window.reset();
            return;
        }
        Summary s{};
        if(window.add(hud_,us,s)) log_summary("views",hud_,s);
    }
    ViewScope(const ViewScope&)=delete;
    ViewScope& operator=(const ViewScope&)=delete;
private:
    std::uint64_t begin_=0;
    bool hud_=false,valid_=false;
};

} // namespace fw031::frame_telemetry

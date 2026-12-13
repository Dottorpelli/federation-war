#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace fw031::frame_telemetry {

// Integer arithmetic: never touch the original engine's x87 timing state.
// Reject counter reversals and unrepresentable intervals, not slow frames.
inline bool duration_us(std::uint64_t begin,std::uint64_t end,std::uint64_t frequency,
                        std::uint32_t& result) noexcept {
    if(end<begin||frequency==0||frequency>1000000000000ull) return false;
    const auto ticks=end-begin;
    const auto seconds=ticks/frequency;
    constexpr auto max_us=(std::numeric_limits<std::uint32_t>::max)();
    if(seconds>max_us/1000000u) return false;
    const auto us=seconds*1000000ull+(ticks%frequency)*1000000ull/frequency;
    if(us>max_us) return false;
    result=static_cast<std::uint32_t>(us);
    return true;
}

inline constexpr std::size_t sample_count=240;
struct Summary {
    std::uint32_t minimum=0,mean=0,p50=0,p95=0,p99=0,maximum=0;
    unsigned over_16ms=0,over_33ms=0,over_100ms=0;
};

class Window {
public:
    bool add(std::uint32_t us,Summary& out) noexcept {
        samples_[size_++]=us;
        if(size_!=samples_.size()) return false;
        std::uint64_t sum=0;
        Summary next{};
        for(const auto sample:samples_) {
            sum+=sample;
            if(sample>16667u) ++next.over_16ms;
            if(sample>33333u) ++next.over_33ms;
            if(sample>100000u) ++next.over_100ms;
        }
        // Fixed-size window and nearest-rank percentiles. No allocation.
        std::sort(samples_.begin(),samples_.end());
        next.minimum=samples_.front();
        next.mean=static_cast<std::uint32_t>(sum/sample_count);
        next.p50=samples_[(sample_count*50+99)/100-1];
        next.p95=samples_[(sample_count*95+99)/100-1];
        next.p99=samples_[(sample_count*99+99)/100-1];
        next.maximum=samples_.back();
        out=next;
        reset();
        return true;
    }
    void reset() noexcept {size_=0;}
    std::size_t size() const noexcept {return size_;}
private:
    std::array<std::uint32_t,sample_count> samples_{};
    std::size_t size_=0;
};

class ContextWindow {
public:
    bool add(bool hud,std::uint32_t us,Summary& out) noexcept {
        if(!known_||hud!=hud_) {
            window_.reset();
            known_=true;hud_=hud;
        }
        return window_.add(us,out);
    }
    void reset() noexcept {known_=false;window_.reset();}
    std::size_t size() const noexcept {return window_.size();}
private:
    Window window_;
    bool known_=false,hud_=false;
};

class FrameIntervals {
public:
    bool observe(std::uint64_t ticks,std::uint64_t frequency,bool hud,Summary& out) noexcept {
        if(!known_||hud!=hud_||frequency!=frequency_) {
            window_.reset();
            known_=true;hud_=hud;frequency_=frequency;last_=ticks;
            return false;
        }
        std::uint32_t us=0;
        const bool valid=duration_us(last_,ticks,frequency,us);
        last_=ticks;
        if(!valid) {
            window_.reset();
            return false;
        }
        return window_.add(hud,us,out);
    }
    void reset() noexcept {known_=false;window_.reset();}
    std::size_t size() const noexcept {return window_.size();}
private:
    ContextWindow window_;
    std::uint64_t last_=0,frequency_=0;
    bool known_=false,hud_=false;
};

} // namespace fw031::frame_telemetry

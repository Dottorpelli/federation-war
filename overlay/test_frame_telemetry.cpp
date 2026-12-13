#include "fw_frame_telemetry_rules.h"
#include <cstdio>
#include <cstdlib>

namespace perf=fw031::frame_telemetry;
namespace {
int checks=0;
void verify(bool ok,int line) {
    ++checks;
    if(!ok) {
        std::fprintf(stderr,"Frame telemetry failure at %d\n",line);
        std::exit(1);
    }
}
}
#define CHECK(x) verify((x),__LINE__)

int main() {
    std::uint32_t us=0;
    CHECK(perf::duration_us(100,300,10000,us)&&us==20000);
    CHECK(perf::duration_us(100,101,3000000,us)&&us==0);
    CHECK(perf::duration_us(10,25,3,us)&&us==5000000);
    CHECK(!perf::duration_us(300,100,10000,us));
    CHECK(!perf::duration_us(0,100,0,us));
    CHECK(!perf::duration_us(0,100,1000000000001ull,us));
    CHECK(!perf::duration_us(0,4295,1,us));
    CHECK(perf::duration_us(0,20000000,10000000,us)&&us==2000000);

    perf::Window window;
    perf::Summary summary{};
    // Descending input proves percentiles come from values, not order.
    for(std::size_t i=perf::sample_count;i>0;--i)
        CHECK(window.add(static_cast<std::uint32_t>(i),summary)==(i==1));
    CHECK(summary.minimum==1&&summary.maximum==240&&summary.mean==120);
    CHECK(summary.p50==120&&summary.p95==228&&summary.p99==238);
    CHECK(summary.over_16ms==0&&summary.over_33ms==0&&summary.over_100ms==0);
    CHECK(window.size()==0);
    const std::array<std::uint32_t,6> boundaries{{16667,16668,33333,33334,100000,100001}};
    for(std::size_t i=0;i<perf::sample_count;++i)
        CHECK(window.add(boundaries[i%boundaries.size()],summary)==(i+1==perf::sample_count));
    CHECK(summary.over_16ms==200&&summary.over_33ms==120&&summary.over_100ms==40);

    perf::ContextWindow context;
    CHECK(!context.add(false,8000,summary)&&context.size()==1);
    CHECK(!context.add(true,33000,summary)&&context.size()==1);
    for(std::size_t i=1;i<perf::sample_count;++i)
        CHECK(context.add(true,33000,summary)==(i+1==perf::sample_count));
    CHECK(summary.minimum==33000&&summary.p99==33000&&summary.maximum==33000);
    CHECK(!context.add(true,100,summary));
    context.reset();CHECK(context.size()==0);

    perf::FrameIntervals intervals;
    constexpr std::uint64_t frequency=1000000;
    CHECK(!intervals.observe(1000,frequency,false,summary)&&intervals.size()==0);
    CHECK(!intervals.observe(17000,frequency,false,summary)&&intervals.size()==1);
    CHECK(!intervals.observe(2000000,frequency,true,summary)&&intervals.size()==0);
    CHECK(!intervals.observe(2030000,frequency,true,summary)&&intervals.size()==1);
    CHECK(!intervals.observe(2000000,frequency,true,summary)&&intervals.size()==0);
    CHECK(!intervals.observe(2100000,frequency*2,true,summary)&&intervals.size()==0);
    intervals.reset();
    std::uint64_t ticks=0;
    CHECK(!intervals.observe(ticks,frequency,true,summary));
    for(std::size_t i=0;i<perf::sample_count;++i) {
        ticks+=i+1==perf::sample_count?2000000u:16000u;
        CHECK(intervals.observe(ticks,frequency,true,summary)==(i+1==perf::sample_count));
    }
    CHECK(summary.p95==16000&&summary.p99==16000&&summary.maximum==2000000);
    CHECK(summary.over_16ms==1&&summary.over_33ms==1&&summary.over_100ms==1);
    std::printf("Frame telemetry: PASS (%d checks)\n",checks);
    return 0;
}

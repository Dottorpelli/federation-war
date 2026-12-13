#pragma once
#include <cstdint>

namespace fw031::crowd_budget {
inline constexpr std::uint32_t stock_bytes=3000000u;
inline constexpr std::uint32_t extra_bytes=3000000u;
static_assert(stock_bytes==0x2dc6c0u);
static_assert(0x927c0u+0x186a0u+stock_bytes==0x387520u);

struct DriverBlock {
    void* memory;
    std::uint32_t bytes;
    std::uint32_t shared;
};
// One contiguous allocation funds every subheap. Retry the original request
// on a fragmented Win32 address space and keep parent and child in sync.
template<class Allocate>
inline DriverBlock reserve(std::uint32_t original,Allocate allocate) {
    if(original<=0xffffffffu-extra_bytes) {
        if(auto* p=allocate(original+extra_bytes))
            return {p,original+extra_bytes,stock_bytes+extra_bytes};
    }
    return {allocate(original),original,stock_bytes};
}
} // namespace fw031::crowd_budget

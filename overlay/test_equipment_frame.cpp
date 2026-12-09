#include "fw_equipment_frame_rules.h"
#include <cstdio>

namespace {
int checks=0,failures=0;
bool contains(fw031::equipment_frame::Rectangle a,fw031::equipment_frame::Rectangle b) {
    return b.x>=a.x&&b.y>=a.y&&b.x+b.width<=a.x+a.width&&b.y+b.height<=a.y+a.height;
}
}
#define CHECK(expression) do { ++checks; if(!(expression)) { ++failures; \
    std::fprintf(stderr,"line %d: %s\n",__LINE__,#expression); } } while(false)

int main() {
    using namespace fw031::equipment_frame;
    for(const Rectangle bitmap : {Rectangle{180,152,105,181},Rectangle{180,274,105,57}}) {
        const auto slices=expand_device_bracket(bitmap);
        CHECK(slices.count==5);
        for(std::size_t i=0;i<slices.count;++i) {
            const auto& s=slices.values[i];
            CHECK(contains(bitmap,s.source));
            CHECK(contains({0,0,285,342},s.destination));
            CHECK(s.source.height==s.destination.height);
            // A second visit must not expand already split frame fragments.
            CHECK(!native_right_quad(s.destination));
        }
        CHECK(slices.values[0].source.y==bitmap.y);
        CHECK(slices.values[0].destination.y+slices.values[0].destination.height==290);
        CHECK(slices.values[0].source.width==slices.values[0].destination.width);
        CHECK(slices.values[2].source.width==slices.values[2].destination.width);
        CHECK(slices.values[4].source.width==slices.values[4].destination.width);
        CHECK(slices.values[2].destination.x==device_bracket.x);
        CHECK(slices.values[4].destination.x+slices.values[4].destination.width==270);
        // Every pixel of the device bracket has exactly one source fragment;
        // alpha is never doubled at caps or at the retained right-hand tail.
        bool coverage=true;
        for(int y=290;y<bitmap.y+bitmap.height;++y) for(int x=128;x<285;++x) {
            int hit=0;
            for(std::size_t i=0;i<slices.count;++i)
                if(contains(slices.values[i].destination,{x,y,1,1})) ++hit;
            coverage=coverage&&hit==1;
        }
        CHECK(coverage);
    }
    for(int slot=0;slot<4;++slot) CHECK(contains(device_bracket,{132+34*slot,295,32,32}));
    CHECK(device_bracket.x>124); // complete native weapon underlay ends at x124
    CHECK(device_bracket.y>289); // cropped 3D preview ends at y289
    CHECK(expand_device_bracket({19,152,105,181}).count==0); // native weapon side unchanged
    CHECK(expand_device_bracket({180,152,105,138}).count==0); // no repeated expansion
    std::printf("Equipment frame: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}

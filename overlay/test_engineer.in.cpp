#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fw_engineer.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {
using std::uint32_t;
using namespace fw031::engineer;
static_assert(sizeof(void*)==4);
struct Block {
    alignas(4) unsigned char memory[1024]{};
    template<class T> void put(unsigned offset,T value) {
        assert(offset+sizeof value<=sizeof memory);
        std::memcpy(memory+offset,&value,sizeof value);
    }
    float number(unsigned offset) const {
        float v;
        std::memcpy(&v,memory+offset,sizeof v);
        return v;
    }
};
Block self,handler,state,item,unit,stock,game,table,node,definition,placed;
unsigned events,limit,sounds,removed;
float firstY,lastY;
float fw_one=1.f,fw_zero=0.f,fw_angle=.7f,fw_fraction=.01f,fw_height=.01f;

float __cdecl mock_frame_seconds_get() {return .1f;}
float __cdecl mock_frame_seconds_avg() {return .1f;}
void* __cdecl mock_send_122_49ab00() {return &game;}
void* __cdecl mock_list_first(void* list) {
    if(list==item.memory+0xe0) return &stock;
    assert(list==table.memory+3*0x9c+0x84);
    return &node;
}
int __cdecl mock_input_dispatch(int,int msg,const float* pos,int id) {
    assert(msg==0x426&&pos&&id==7);
    if(!events) firstY=pos[1];
    lastY=pos[1];++events;
    return 1;
}
double __cdecl mock_vec3_normalize_53ca50(float* v) {
    const float len=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    assert(len>0);
    for(int i=0;i<3;i++) v[i]/=len;
    return len;
}
int __cdecl mock_global_5b7ec4_get(){return 1;}
void* __cdecl mock_message_deliver(int,int,int msg,int,int){
    assert(msg==0x113);
    return events<limit?&placed:nullptr;
}
int __cdecl mock_crt_rand_54e0bf(){return 50;}
int __cdecl mock_global_5b7f14_get(){return 1;}
int __cdecl mock_ray_sphere_tree_trace_549420(){return 0;}
int __cdecl mock_grid_tri_height_544540(){return 1;}
int __cdecl mock_sound_play_slot_plain_4f4870(){++sounds;return 1;}
void __cdecl mock_list_remove(){++removed;}
void __cdecl mock_send_114_49ae00(){}
void __cdecl mock_list_nonempty_or_dispatch_42da70(){}
int __cdecl mock_message_on_2_release_notify_538140(){return 0;}
int __cdecl mock_entry_consume_dispatch_113_42e050(){return 0;}

@NATIVE@

void init(float remaining=10.f) {
    self.put(0x2c,&handler);handler.put(8,&state);state.put(0,&item);
    item.put(0xf8,&unit);item.put(0x98,-5.f);unit.put(0x10,7);
    game.put(0xa0,&table);stock.put(0x1c,3);stock.put(0x98,remaining);
    node.put(8,&definition);
    limit=128;events=sounds=removed=0;
}
int run(bool active,float x,float elapsed) {
    float point[3]={x,0,0};
    state.put(8,elapsed);
    auto values=settings(active,30,.2f,item.number(0x98),15,4);
    const auto before=events;
    const auto result=fw_engineer_native(&self,0,0x23c,point,nullptr,&values);
    assert(values.placed==events-before);
    return result;
}
}
void test_engineer() {
    for(int id=92;id<130;++id) {
        assert(eligible(true,169,id,id)==(id==116||id==117));
        assert(!eligible(false,169,id,id)&&!eligible(true,169,id,120)&&!eligible(true,168,id,id));
    }
    init();assert(run(false,20,5)==1&&events==5&&stock.number(0x98)==5.f);
    assert(std::abs(firstY-7.5f)<.001f&&std::abs(lastY+4.5f)<.001f);
    init();assert(run(false,40,5)==4&&!events);
    init();assert(run(false,20,2.5f)==0x40&&!events);
    init();assert(run(true,40,2.49f)==0x40&&!events);
    init();assert(run(true,46,5)==4&&!events);
    init();assert(run(true,40,2.5f)==1&&events==10&&stock.number(0x98)==5.f);
    assert(std::abs(firstY-11.25f)<.001f&&std::abs(lastY+9.f)<.001f);
    assert(item.number(0x98)==-5.f&&state.number(8)==0.f&&!removed);
    assert(run(true,40,2.5f)==1&&events==20&&stock.number(0x98)==0.f&&removed==1);
    init();limit=0;assert(run(true,20,5)==0x100&&!events&&stock.number(0x98)==10.f);
    init();limit=3;assert(run(true,20,5)==1&&events==3&&stock.number(0x98)==5.f);
    assert(settings(true,30,.2f,-1.5f,15,4).negative_count==-1.5f);
    std::puts("FW Lay Mines native x86 passed: 5/10, reach, width, cooldown, stock, owner policy and pool exhaustion.");
}

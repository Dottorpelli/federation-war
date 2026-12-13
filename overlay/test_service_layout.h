#pragma once
#include "fw_service_layout.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

inline void test_service_layout() {
    using fw031::dossier_geometry::Rect;
    namespace s=fw031::service;
    const auto require=[](bool pass,int line) {
        if(!pass) {
            std::fprintf(stderr,"Service ribbon layout failed at line %d\n",line);
            std::exit(1);
        }
    };
#define FW_RIBBON_TEST(expr) require((expr),__LINE__)
    // User's UnitDescription crop, in view-local units at three display
    // pixels per logical unit. A translated panel must work identically.
    for(float dx:{0.f,88.f,320.f}) {
        const Rect portrait{dx+14,12,64,64},badge{dx+14,80,64,64};
        const Rect weapon{dx+86,11,32,32},armour{dx+86,45,32,32};
        s::RibbonLayout layout;
        FW_RIBBON_TEST(s::ribbon_layout(portrait,badge,weapon,armour,layout));
        for(int i=0;i<s::ribbon_controls;++i) {
            const auto r=layout.rects[i];
            FW_RIBBON_TEST(r.x>=armour.x&&r.x+r.w<=armour.x+32);
            FW_RIBBON_TEST(r.y>armour.y+armour.h&&r.y+r.h<=badge.y+48);
            if(i<s::ribbon_rows) {
                FW_RIBBON_TEST(r.w==30&&r.h==8&&r.x==armour.x+1);
                FW_RIBBON_TEST(r.y==badge.y+1+9.f*static_cast<float>(i));
                FW_RIBBON_TEST(r.x+r.w/2==armour.x+armour.w/2);
            } else {
                FW_RIBBON_TEST(r.w==12&&r.h==10&&r.y==badge.y+38);
                FW_RIBBON_TEST(r.x==armour.x+(i==s::ribbon_rows?3:17));
            }
            for(int j=0;j<i;++j) {
                const auto p=layout.rects[j];
                FW_RIBBON_TEST(r.x+r.w<p.x||p.x+p.w<r.x||r.y+r.h<p.y||p.y+p.h<r.y);
            }
        }
        // Check every logical mouse position, including the single-unit
        // gaps between the bars and the gap between the two page buttons.
        for(int y=0;y<50;++y) for(int x=0;x<32;++x) {
            const float px=armour.x+static_cast<float>(x),py=badge.y+static_cast<float>(y);
            int hit=-1;
            for(int i=0;i<s::ribbon_controls;++i) {
                const auto r=layout.rects[i];
                if(px>=r.x&&px<r.x+r.w&&py>=r.y&&py<r.y+r.h) {
                    FW_RIBBON_TEST(hit==-1);
                    hit=i;
                }
            }
            int expected=-1;
            if(x>=1&&x<=30&&y<37&&y%9!=0) expected=y/9;
            if(y>=38&&y<48) {
                if(x>=3&&x<15) expected=4;
                if(x>=17&&x<29) expected=5;
            }
            FW_RIBBON_TEST(hit==expected);
        }
        FW_RIBBON_TEST(s::ribbon_layout(portrait,badge,weapon,{armour.x,armour.y,0,0},layout));
        FW_RIBBON_TEST(!s::ribbon_layout({},badge,weapon,armour,layout));
        FW_RIBBON_TEST(!s::ribbon_layout(portrait,{},weapon,armour,layout));
        FW_RIBBON_TEST(!s::ribbon_layout(portrait,badge,{},armour,layout));
        FW_RIBBON_TEST(!s::ribbon_layout(portrait,badge,weapon,{},layout));
        FW_RIBBON_TEST(!s::ribbon_layout(portrait,badge,weapon,weapon,layout));
        FW_RIBBON_TEST(!s::ribbon_layout(portrait,portrait,weapon,armour,layout));
        auto bad=armour;
        bad.x=std::numeric_limits<float>::quiet_NaN();
        FW_RIBBON_TEST(!s::ribbon_layout(portrait,badge,weapon,bad,layout));
        FW_RIBBON_TEST(!s::ribbon_layout({1950,12},{1950,80},{2022,11},{2022,45},layout));
        FW_RIBBON_TEST(!s::ribbon_layout({14,1940},{14,2008},{86,1939},{86,1973},layout));
    }

    s::RibbonPage page;
    for(int count=0;count<=64;++count) {
        page.reset(count);
        FW_RIBBON_TEST(!page.turn(false));
        int shown=0;
        do {
            FW_RIBBON_TEST(page.index(-1)==-1&&page.index(4)==-1);
            for(int row=0;row<4;++row) {
                FW_RIBBON_TEST(page.index(row)==(shown<count?shown:-1));
                if(shown<count) ++shown;
            }
            FW_RIBBON_TEST(page.can_turn(true)==(shown<count));
        } while(page.turn(true));
        FW_RIBBON_TEST(shown==count);
        int expected=count?(count-1)/4*4:0;
        while(page.turn(false)) {
            expected-=4;
            FW_RIBBON_TEST(expected>=0&&page.index(0)==expected);
        }
        FW_RIBBON_TEST(expected==0);
    }
    page.reset(9);
    FW_RIBBON_TEST(page.turn(true)&&page.turn(true)&&page.index(0)==8);
    page.reset(1);
    FW_RIBBON_TEST(page.index(0)==0&&page.index(1)==-1&&!page.can_turn(false));
    page.reset(-1);
    FW_RIBBON_TEST(page.index(0)==-1&&!page.can_turn(true));
    std::puts("Service ribbon layout: PASS (native anchors, non-overlapping targets, 0-64 awards, both directions, selection reset)");
#undef FW_RIBBON_TEST
}

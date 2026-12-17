#include "../src/ui/taskbar/region.h"
#include "../src/ui/mosaic/endpoints.h"
#include "../src/ui/taskbar/intervals.h"
#include "../src/ui/mosaic/sampling.h"
#include "../src/ui/composition/motion.h"
#include <iostream>
#include <limits>
#include <string_view>

int main(int argc, char** argv) {
    using namespace layout;
    const std::string_view scenario=argc==2?argv[1]:"";
    if (scenario=="mixed") {
        using namespace taskbar;
        const Section low{0,0,84,48,1,false},high{0,0,88,48,1.5,true};
        if (low.rows()!=13 || high.rows()!=21 || low.columns()!=28 || high.columns()!=44) return 100;
        if (high.box().height!=88 || high.box().width!=48) return 101;
        auto narrow=low;narrow.length=1;
        return narrow.columns()==0?0:102;
    }
    if (scenario=="accents") {
        using namespace mosaic;
        auto line=endpoints({4,4,4,4,4},5);
        if (line.size()!=2 || line[0].x!=0 || line[1].x!=4 || line[0].y!=2) return 103;
        if (!endpoints({0,0},5).empty() || endpoints({7,5,7},3).empty()) return 104;
        for (unsigned i=0;i<128;++i) {
            auto a=accent(line,i,0,false),b=accent(line,i,0,true);
            if (a.along!=b.along || a.cross!=2 || a.color==b.color ||
                a.color!=accent(line,i,0,false).color) return 105;
        }
        return 0;
    }
    if (scenario=="regions") {
        using namespace taskbar;
        Box bar{0,0,300,48};
        std::vector<Box> buttons{{90,0,40,48},{138,0,40,48}};
        auto free=subtract(bar,{{0,0,30,48},buttons[0],buttons[1],{260,0,40,48}},false);
        if (slotsFor(free,bar,buttons,false,true)!=std::vector<Interval>{{30,90},{178,260}} ||
            slotsFor(free,bar,buttons,false,false)!=std::vector<Interval>{{178,260}}) return 94;
        Registry group;
        int a=0,b=0;
        Origin left{-1080,-100},right{0,0};
        // Reverse cold-start order, including a delayed second dispatcher.
        Route pinned{1,right,1,0,false,2};
        if (group.publish(&b,right,{false,false},pinned).selected ||
            group.publish(&b,right,{true,true},pinned).selected ||
            group.publish(&a,left,{false,false},pinned).selected ||
            group.publish(&a,left,{true,true},pinned).selected!=1 ||
            group.publish(&b,right,{true,true},pinned).selected) return 109;
        group.remove(&a);
        if (group.publish(&b,right,{true,true},pinned).selected ||
            group.publish(&a,left,{true,true},pinned).selected!=1) return 110;
        group.remove(&a);group.remove(&b);
        Route route{1,right,0,1,false};
        if (group.publish(&a,left,{true,true},route).selected) return 95;
        if (group.publish(&b,right,{true,true},route).selected!=4) return 96;
        if (group.publish(&b,right,{true,false},route).selected!=4) return 97;
        group.remove(&a);
        if (group.publish(&b,right,{true,true},route).selected!=2) return 98;
        route={2,left,0,0,false};
        if (group.publish(&a,left,{false,true},route).selected!=2) return 99;
        route={3,left,3,0,false};
        if (group.publish(&b,right,{true,true},route).selected!=3) return 106;
        group.remove(&a);
        if (group.publish(&b,right,{true,true},route).selected!=1) return 107;
        group.remove(&b);
        route={4,left,0,0,true};
        if (group.publish(&a,std::nullopt,{true},route).selected!=1 ||
            group.publish(&b,std::nullopt,{true},route).first!=2) return 108;
        return 0;
    }
    if (scenario=="free-space") {
        using namespace taskbar;
        const Box t{10,0,300,48};
        std::vector<Box> boxes{{260,0,100,48},{50,0,50,48},{90,0,35,48},{-10,0,30,48},{125,0,15,48},{60,0,10,48},{190,50,300,30}};
        auto plan=subtract(t,boxes,false);
        if (plan.occupied!=std::vector<Interval>{{10,20},{50,140},{260,310}} ||
            plan.available!=std::vector<Interval>{{20,50},{140,260}} || plan.widest()->length()!=120) return 70;
        for (auto& b:boxes) b=flow(b,true);
        if (subtract(flow(t,true),boxes,true).available!=plan.available) return 71;
        if (subtract(t,{t},false).widest() || subtract(t,{},false).widest()->length()!=300) return 72;
        // Deterministic randomized oracle: independently mark each native
        // occupied physical column and check the complement exactly.
        uint32_t seed=0x0fac1234;
        auto random=[&] {seed=seed*1664525u+1013904223u;return seed;};
        for (unsigned run=0;run<10000;++run) {
            std::vector<Box> native;
            bool used[128]{};
            for (unsigned i=0,n=random()%20;i<n;++i) {
                const int x=int(random()%192)-32,w=1+int(random()%80);
                native.push_back({double(x),0,double(w),48});
                for (int k=(std::max)(0,x);k<(std::min)(128,x+w);++k) used[k]=true;
            }
            std::vector<Interval> expected;
            for (int k=0;k<128;) {
                if (used[k]) {++k;continue;}
                const int start=k;while(k<128 && !used[k]) ++k;
                expected.push_back({double(start),double(k)});
            }
            if (subtract({0,0,128,48},native,false).available!=expected) return 73;
            for (auto& box:native) box=flow(box,true);
            if (subtract({0,0,48,128},native,true).available!=expected) return 74;
        }
        return 0;
    }
    if (scenario=="marquee") {
        auto loop=motion::Loop::text(100);
        if (std::abs(loop.progress(loop.seconds*3.25)-0.25)>1e-8 ||
            std::abs(loop.offset(loop.seconds*3.25)-29)>1e-8) return 99;
        if (loop.distance!=116 || loop.steps || std::abs(loop.offset(0.5)-12)>0.001) return 23;
        if (std::abs(loop.offset(5.5)-16)>0.001 || loop.offset(-1)!=0) return 24;
        return 0;
    }
    if (scenario=="mosaic") {
        using namespace mosaic;
        if (gridRows(48)!=13 || gridRows(60)!=17 || gridRows(96)!=29 || gridRows(10)!=0 ||
            !han(0x9b31) || !han(0x20000) || han('A')) return 50;
        Columns across,down;
        for (int i=0;i<2;++i) { append(across,{1,3,4},3,false);append(down,{1,3,4},3,true); }
        if (across!=Columns{1,3,4,0,1,3,4} || down!=Columns{3,2,4,0,3,2,4} ||
            extent(13)!=38 || pitch-dot!=1 || 2*pitch-dot!=4) return 53;
        uint8_t thin[144]{};
        for (int i=0;i<12;++i) { thin[5*12+i]=255; thin[12*i+5]=255; }
        auto shape=sample(thin,12,12,3,3,true);
        if (shape!=Columns{2,7,2} || sample(thin,12,12,3,3,false)==shape) return 51;
        uint8_t filled[32]; std::fill_n(filled,32,255);
        if (sample(filled,1,32,1,32,true)!=Columns{0xffffffffu}) return 52;
        uint8_t slots[9]={255,110,255,255,110,255,255,110,255};
        if (sample(slots,3,3,3,3,true)!=Columns{7,0,7}) return 27;
        auto loop=motion::Loop::dots(14,7);
        if (loop.offset(0.099)!=0 || loop.offset(0.1)!=2 || loop.offset(0.6)!=12 ||
            loop.offset(0.7)!=0 || loop.offset(0.8)!=2) return 28;
        return 0;
    }
    return 1; // CTest always selects an explicit active scenario.
}

#include "../src/ui/taskbar/band.h"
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
        Band desktop;
        int a=0,b=0;
        const Section low{0,0,84,48,1,false},high{0,0,88,48,1.5,true};
        if (low.rows()!=13 || high.rows()!=21 || low.columns()!=28 || high.columns()!=44) return 100;
        desktop.publish(&a,{-1920,0},{low});
        auto right=desktop.publish(&b,{0,0},{high});
        if (!right.mixedAxes || !right.mixedRows || right.cells!=4 ||
            right.dotOffset(right.local.at(0))!=44 || right.local[0].offset!=84) return 101;
        auto narrow=low;narrow.length=1;
        if (narrow.columns()!=0) return 102;
        auto same=desktop.publish(&b,{0,0},{narrow,low});
        if (same.squareDots() || same.columns!=56 || same.dotOffset(same.local.at(1))!=28) return 103;
        return 0;
    }
    if (scenario=="band") {
        using namespace taskbar;
        Band group;
        int a=0,b=1,c=2;
        auto now=Band::Clock::now();
        std::vector<Section> left{{0,0,30,48,1,false},{96,0,60,48,1,false}};
        std::vector<Section> center{{40,0,120,48,1.5,false}};
        std::vector<Section> right{{100,0,90,48,1,true}};
        group.publish(&b,{0,0},center,now);
        group.publish(&c,{1920,-100},right,now);
        auto l=group.publish(&a,{-1920,300},left,now);
        auto m=group.publish(&b,{0,0},center,now);
        auto r=group.publish(&c,{1920,-100},right,now);
        if (l.length!=300 || l.local.size()!=2 || l.local[1].offset!=30 ||
            m.local[0].offset!=90 || r.local[0].offset!=210 || r.columns!=120 ||
            m.local[0].column!=30 || r.local[0].column!=90 || r.rows!=13) return 94;
        if (r.local[0].area.box().y!=100 || r.local[0].area.box().height!=90) return 95;
        int extra=0;
        if (!group.publish(&extra,{0,0},center,now).local.empty()) return 96;
        group.remove(&a);
        auto moved=group.publish(&c,{0,-960},right,now);
        if (moved.local[0].offset!=0 || moved.length!=210) return 97;
        if (group.publish(&b,{0,0},center,now+std::chrono::seconds(3)).length!=120) return 98;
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

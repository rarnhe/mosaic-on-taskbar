#include "../src/taskbar/lifecycle.h"
#include "../src/mosaic/endpoints.h"
#include "../src/taskbar/intervals.h"
#include "../src/mosaic/sampling.h"
#include "../src/composition/motion.h"
#include <iostream>
#include <limits>
#include <string_view>

int main(int argc, char** argv) {
    using namespace layout;
    const std::string_view scenario=argc==2?argv[1]:"";
    if (scenario=="start-hwnd") {
        using namespace taskbar;
        Bar b{397030,2,{-1920,1032,1920,48},false,1,7792,1234};
        b.startWindow=459326;b.startRect={-1203,1032,45,48};b.bridge=787180;
        auto slots=nativeSections(b,1,true,{});
        if (slots.size()!=2 || slots[0].length!=717 || slots[1].along!=1203) return 204;
        Controls uia;
        uia.start={-1224,1032,45,48};
        uia.occupied={{-1920,1032,80,48},{-150,1032,150,48}};
        slots=nativeSections(b,1,true,uia);
        if (slots.size()!=2 || slots[0].along!=80 || slots[0].length!=616 ||
            slots[1].along!=1224 || slots[1].length!=546) return 205;
        // Local coordinates from another root must not displace Start.
        uia.start={696,0,45,48};
        return nativeSections(b,1,true,uia).front().length==637?0:206;
    }
    if (scenario=="native-association") {
        using namespace taskbar;
        Bar b{2,20,{-1920,1032,1920,48},false,1,42,1234};
        b.startRect={-1920,1032,48,48};
        Controls legacy;
        legacy.list={-1872,1032,1872,48};
        if (!nativeSections(b,1,true,legacy).empty() || nativeSections(b,1,false,legacy)[0].length) return 194;
        legacy.occupied={{-1872,1032,224,48},{-180,1032,180,48}};
        legacy.hasButtons=true;
        auto left=nativeSections(b,1,false,legacy);
        if (left.size()!=1 || left[0].along!=272 || left[0].length!=1468) return 195;
        legacy.start={-1224,1032,45,48};
        auto center=nativeSections(b,1,true,legacy);
        if (center.size()!=2 || center[0].along!=272 || center[1].along!=1224) return 196;
        return 0;
    }
    if (scenario=="hwnd-lifecycle") {
        using namespace taskbar;
        Bar a{1,10,{-3000,1872,1080,48},false,0,42,123};
        a.startWindow=77;a.startRect={-2548,1872,45,48};a.bridge=1234;
        auto b=a;
        b.index=2;
        if (!a.sameLayout(b)) return 180;
        ++b.startRect.x;
        if (!a.sameOwner(b) || a.sameLayout(b)) return 181;
        b=a;++b.bridge;if (a.sameLayout(b)) return 182;
        b=a;++b.process;if (a.sameOwner(b)) return 183;
        b=a;++b.thread;if (a.sameOwner(b)) return 184;
        b=a;++b.monitor;if (a.sameOwner(b)) return 185;
        b=a;++b.client.width;if (a.sameLayout(b)) return 186;
        b=a;++b.window;if (a.sameOwner(b)) return 187;
        return 0;
    }
    if (scenario=="mixed") {
        using namespace taskbar;
        for (Box edge:std::vector<Box>{{0,-46,1920,48},{0,1078,1920,48},{-46,0,48,1080},{1918,0,48,1080}}) {
            if (!concealedEdge(edge,{0,0,1920,1080})) return 151;
        }
        if (concealedEdge({0,1032,1920,48},{0,0,1920,1080})) return 152;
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
    if (scenario=="three-screens") {
        using namespace taskbar;
        // Native enumeration order C, B, A. All three can share a UI thread.
        std::vector<Box> monitors{{0,0,1920,1080},{-1920,0,1920,1080},{-3000,0,1080,1920}};
        if (readingOrder(monitors)!=std::vector<size_t>{2,1,0}) return 110;
        std::vector<size_t> perm{0,1,2};
        do {
            auto order=readingOrder({monitors[perm[0]],monitors[perm[1]],monitors[perm[2]]});
            for (unsigned i=0;i<3;++i) {
                if (perm[order[i]]!=2-i || firstRegion(i,true)!=2*i+1 ||
                    firstRegion(i,false)!=i+1) return 111;
            }
        } while (std::next_permutation(perm.begin(),perm.end()));
        return 0;
    }
    if (scenario=="equal-bars") {
        using namespace taskbar;
        Bar b{2,20,{-1920,1032,1920,48},false,1,42,123};
        Bar c{3,30,{0,1032,1920,48},true,2,42,123};
        b.startRect={-1080,1032,48,48};c.startRect={840,1032,48,48};
        if (b.sameOwner(c) || b.sameLayout(c) || firstRegion(b.index,true)!=3 ||
            firstRegion(c.index,true)!=5) return 117;
        if (nativeSections(b,1.25,true,{})!=nativeSections(c,1.25,true,{})) return 118;
        Box edge{-12,1036,24,40};
        if (centerInside(edge,b.client) || !centerInside(edge,c.client)) return 119;
        return 0;
    }
    if (scenario=="regions") {
        using namespace taskbar;
        Box bar{0,0,300,48};
        std::vector<Box> buttons{{90,0,40,48},{138,0,40,48}};
        auto free=subtract(bar,{{0,0,30,48},buttons[0],buttons[1],{260,0,40,48}},false);
        if (slotsFor(free,bar,buttons,false,true)!=std::vector<Interval>{{30,90},{178,260}} ||
            slotsFor(free,bar,buttons,false,false)!=std::vector<Interval>{{178,260}}) return 94;
        // Offsets, negative coordinates, mixed screen orientations and two rows.
        std::vector<Box> monitors{{0,0,1920,1080},{-1080,1080,1080,1920},
                                  {0,1080,1920,1080},{-1080,-840,1080,1920}};
        auto order=readingOrder(monitors);
        if (order!=std::vector<size_t>{3,0,1,2}) return 95;
        std::reverse(monitors.begin(),monitors.end());
        if (readingOrder(monitors)!=std::vector<size_t>{0,3,2,1}) return 96;
        if (firstRegion(0,true)!=1 || firstRegion(1,true)!=3 || firstRegion(2,false)!=3) return 97;
        // An auxiliary toggle before Start must not extend the central group.
        buttons.push_back({0,0,30,48});
        if (slotsFor(free,bar,buttons,false,true,buttons.front())!=std::vector<Interval>{{30,90},{178,260}}) return 98;
        auto noWidgets=subtract(bar,{buttons[0],buttons[1]},false);
        if (slotsFor(noWidgets,bar,buttons,false,true,buttons.front()).front()!=Interval{0,90}) return 99;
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

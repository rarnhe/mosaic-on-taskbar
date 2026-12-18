#include "../src/ui/taskbar/lifecycle.h"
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
    if (scenario=="start-hwnd") {
        using namespace taskbar;
        Bar b{397030,2,{-1920,1032,1920,48},false,false,1,7792};
        Bar c{724416,3,{0,1032,1920,48},true,false,2,7792};
        b.startWindow=459326;b.startRect={-1203,1032,45,48};b.bridge=787180;
        c.startWindow=1704800;c.startRect={739,1032,45,48};c.bridge=592808;
        Evidence e;e.host={0,0,1920,48};e.start=Box{718,0,45,48};
        if (!localPeer({*e.start,*e.start},1,{}) ||
            !localPeer({{897.5,0,56.25,60},*e.start},1.25,{}) ||
            localPeer({b.startRect,*e.start},1,{})) return 204;
        Lifecycle l;l.refresh({c,b});
        auto token=std::make_shared<int>();
        auto m=l.bind(token,e,7792);
        if (!m.identity.bar || m.identity.bar->index!=1 || std::wstring_view(m.source)!=L"start-hwnd") return 205;
        b.startRect.x=-1181;
        l.refresh({});l.refresh({b,c});
        e.start->x=740;
        if (l.bind(token,e,7792).identity.bar) return 206;
        l.publishStarts({{b,{-1180,1032,45,48}},{c,{740,1032,45,48}}});
        if (l.bind(token,e,7792).identity.bar) return 207;
        e.window=c.window;e.bridge=c.bridge;
        if (std::wstring_view(l.bind(token,e,7792).source)!=L"bridge-hwnd") return 208;
        c.bridge=1234;l.refresh({c,b});e.window=e.bridge=0;
        if (l.bind(token,e,7792).identity.bar) return 209;
        return 0;
    }
    if (scenario=="native-association") {
        using namespace taskbar;
        Bar a{1,10,{-3000,1872,1080,48},false,false,0,42};
        Bar b{2,20,{-1920,1032,1920,48},false,false,1,42};
        Bar c{3,30,{0,1032,1920,48},true,false,2,42};
        Lifecycle life;
        life.refresh({c,a,b});
        auto left=std::make_shared<int>(),right=std::make_shared<int>();
        Evidence e;
        e.host={0,0,1920,48};
        e.start=Box{840,0,48,48};
        e.anchors.resize(7,{{840,0,48,48},{840,0,48,48}});
        // Reproduce island=0, centers=0/7, equal sizes, same dispatcher.
        if (life.bind(left,e,42).identity.bar) return 194;
        NativeStart sb{b,{-1080,1032,48,48}},sc{c,{784,1032,48,48}};
        life.publishStarts({sb});
        if (life.bind(left,e,42).identity.bar) return 195;
        life.publishStarts({sb,{c,{840,1032,48,48}}});
        if (life.bind(left,e,42).identity.bar) return 196;
        life.publishStarts({sc,sb});
        auto B=life.bind(left,e,42);
        if (!B.identity.bar || B.identity.bar->window!=2 || firstRegion(B.identity.bar->index,true)!=3 ||
            std::wstring_view(B.source)!=L"native-start") return 197;
        e.start->x=784;
        auto C=life.bind(right,e,42);
        if (!C.identity.bar || C.identity.bar->window!=3 || firstRegion(C.identity.bar->index,true)!=5) return 198;
        life.refresh({});
        life.refresh({b,c});
        life.publishStarts({});
        e.scale=1.25;
        e.host={0,0,1536,38.4};
        e.hit={2,-1010,1052,728,16};
        auto hit=life.bind(left,e,42);
        if (!hit.identity.bar || hit.identity.bar->window!=2 ||
            std::wstring_view(hit.source)!=L"pointer-hwnd") return 199;
        e.hit={3,911,1052,10,16};
        if (life.bind(right,e,42).identity.bar) return 200;
        e.hit={3,910,1052,728,16};
        auto other=life.bind(right,e,42);
        if (!other.identity.bar || other.identity.bar->window!=3) return 201;
        e.hit={};
        if (!life.bind(left,e,42).identity.bar) return 202;
        e.window=2;
        if (std::wstring_view(life.bind(left,e,42).source)!=L"island-hwnd") return 203;
        return 0;
    }
    if (scenario=="hwnd-lifecycle") {
        using namespace taskbar;
        std::vector<Bar> bars{{1,10,{-3000,1872,1080,48},false,false,0,42},
                              {2,20,{-1920,1032,1920,48},false,false,1,42},
                              {3,30,{0,1032,1920,48},true,false,2,42}};
        std::vector<unsigned> order{0,1,2};
        do {
            Lifecycle lifetime;
            lifetime.refresh(bars);
            std::vector<std::shared_ptr<int>> hosts;
            std::vector<Evidence> evidence(3);
            for (unsigned i=0;i<3;++i) {
                hosts.push_back(std::make_shared<int>());
                evidence[i].host={0,0,bars[i].client.width,48};
                evidence[i].anchors.resize(i?7:3,{{0,0,20,20},{}});
            }
            auto observe=[&](unsigned i){return lifetime.bind(hosts[i],evidence[i],42,true);};
            // Neither horizontal host has any unique evidence yet.
            if (observe(1).identity.bar || observe(2).identity.bar) return 180;
            evidence[2].window=3;
            for (auto i:order) observe(i);
            evidence[2].window=0;
            for (auto i:order) {
                auto a=observe(i);
                if (a.count!=3 || !a.identity.bar || a.identity.bar->window!=i+1 ||
                    firstRegion(a.identity.bar->index,true)!=1+2*i ||
                    firstRegion(a.identity.bar->index,false)!=1+i) return 181;
                if (i==1 && std::wstring_view(a.source)!=L"unique-remaining") return 182;
            }
            // Normal requests must drop an earlier opt-in lease, even with
            // just one free window. A native link always beats elimination.
            if (lifetime.bind(hosts[1],evidence[1],42).identity.bar) return 189;
            if (!observe(1).identity.bar) return 190;
            evidence[1].window=2;
            auto direct=lifetime.bind(hosts[1],evidence[1],42,true);
            if (!direct.identity.bar || std::wstring_view(direct.source)!=L"island-hwnd") return 191;
            evidence[1].window=99;
            if (observe(1).identity.bar) return 192;
            evidence[1].window=0;
            if (!observe(1).identity.bar) return 193;
            // Duplicate observer, template replacement, native removal and reordering.
            if (lifetime.bind(std::make_shared<int>(),evidence[1],42,true).identity.bar) return 183;
            hosts[1]=std::make_shared<int>();
            auto rebound=observe(1);
            if (!rebound.identity.bar || rebound.identity.bar->window!=2) return 184;
            auto remaining=bars;
            remaining.erase(remaining.begin()+1);
            remaining.back().index=1;
            lifetime.refresh(remaining);
            if (observe(1).identity.bar) return 185;
            auto c=observe(2);
            if (c.count!=2 || !c.identity.bar || c.identity.bar->index!=1) return 186;
            lifetime.refresh({});
            if (observe(0).identity.bar || observe(2).count) return 187;
            lifetime.refresh(bars);
            if (observe(1).identity.bar || observe(2).identity.bar) return 188;
        } while (std::next_permutation(order.begin(),order.end()));
        return 0;
    }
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
    if (scenario=="three-screens") {
        using namespace taskbar;
        // Native enumeration order C, B, A. All three can share a UI thread.
        std::vector<Box> monitors{{0,0,1920,1080},{-1920,0,1920,1080},{-3000,0,1080,1920}};
        std::vector<Bar> bars{{3,30,{0,1032,1920,48},true,true},
                              {2,20,{-1920,1032,1920,48},false,true},
                              {1,10,{-3000,1872,1080,48},false,true}};
        auto order=readingOrder(monitors);
        for (unsigned i=0;i<order.size();++i) bars[order[i]].index=i;
        for (auto const& b:bars) {
            Evidence e;
            e.host={0,0,b.client.width,48};
            // Clipped buttons differ by more than the precise layout tolerance.
            e.anchors={{{b.client.x+320,b.client.y+4,44,40},{318,0,48,48}},
                       {{b.client.x+389,b.client.y+6,38,36},{384,0,48,48}}};
            auto match=identify(bars,e);
            if (!match.bar || match.votes!=2 || match.bar->window!=b.window ||
                firstRegion(match.bar->index,true)!=b.window*2-1 ||
                firstRegion(match.bar->index,false)!=b.window) return 111;
            auto host=preciseHost(*match.bar,e);
            if (!host || host->x!=b.client.x || host->y!=b.client.y) return 112;
            e.host.width-=120;
            if (preciseHost(*match.bar,e)) return 113;
            e.anchors.clear();
            auto cached=identify(bars,e,match.bar);
            if (!cached.bar || cached.bar->window!=b.window) return 114;
        }
        // Primary C and the two secondaries are on distinct dispatchers.
        Evidence e;e.host={0,0,1920,48};
        bars[0].sameThread=false;
        auto secondary=identify(bars,e);
        if (!secondary.bar || secondary.bar->window!=2) return 115;
        for (auto& b:bars) b.sameThread=b.primary;
        auto primary=identify(bars,e);
        if (!primary.bar || primary.bar->window!=3) return 116;
        return 0;
    }
    if (scenario=="equal-bars") {
        using namespace taskbar;
        std::vector<Bar> bars{{2,20,{-1920,1032,1920,48},false,true,0},
                              {3,30,{0,1032,1920,48},true,true,1}};
        Evidence e;e.host={0,0,1536,38.4};e.scale=1.25;
        if (identify(bars,e).bar) return 117;
        e.anchors={{{-970,1034,40,42},{752,0,38,38}}};
        auto left=identify(bars,e);
        if (!left.bar || left.bar->window!=2) return 118;
        e.anchors.push_back({{940,1034,40,42},{752,0,38,38}});
        if (identify(bars,e).bar) return 119;
        auto held=identify(bars,e,left.bar);
        if (!held.bar || held.bar->window!=2) return 120;
        e.window=3;
        auto direct=identify(bars,e,left.bar);
        if (!direct.bar || direct.bar->window!=3) return 121;
        e.window=99;e.anchors.clear();
        bars[0].monitor=40; // stale cached handle
        if (identify(bars,e,left.bar).bar) return 122;
        e.anchors={{{-12,1036,24,40},{0,0,24,40}}}; // center exactly x=0
        auto edge=identify(bars,e);
        if (!edge.bar || edge.bar->window!=3) return 123;
        bars.push_back({4,50,{1920,1032,1920,48},false,true,2});
        e.anchors={{{2460,1036,24,40},{0,0,24,40}}};
        auto right=identify(bars,e);
        if (!right.bar || right.bar->window!=4) return 124;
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

#include "../src/ui/taskbar/band.h"
#include "../src/ui/taskbar/session.h"
#include "../src/ui/taskbar/intervals.h"
#include "../src/ui/watcher/weather_state.h"
#include "../src/ui/watcher/gap_stability.h"
#include "../src/ui/mosaic/sampling.h"
#include "../src/ui/shared/motion.h"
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
    if (scenario=="session") {
        taskbar::Session session;
        auto now=std::chrono::steady_clock::now();
        int first=0,second=1;
        if (session.observe(&second,false,true,now) || session.observe(&first,true,false,now)) return 90;
        if (!session.observe(&first,true,true,now) || !session.observe(&second,false,false,now)) return 91;
        if (session.observe(&first,true,false,now)) return 92;
        session.observe(&first,true,true,now);
        session.observe(&second,true,true,now);
        session.remove(&first);
        if (!session.observe(&first,false,true,now) ||
            session.observe(&first,false,true,now+std::chrono::seconds(3))) return 93;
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
        return 0;
    }
    if (scenario=="gap-stability") {
        GapStability gate;
        auto now=GapClock::now();
        GapReading r{{10,4,136,40},{515.5,4,48,40},0,0,48,515.5,369.5,1};
        if (gate.observe(r,now) || gate.samples()!=1 || expansionWidth(r)!=515) return 40;
        for (int i=1;i<=4;++i) if (gate.observe(r,now+std::chrono::milliseconds(i*50))) return 41;
        auto moving=r;moving.start.x+=20;moving.proposedWidth+=20;moving.gap+=20;
        if (gate.observe(moving,now+std::chrono::milliseconds(225)) || gate.samples()!=1) return 42;
        now+=std::chrono::milliseconds(250);
        for (int i=0;i<3;++i) if (gate.observe(r,now+std::chrono::milliseconds(i*250))) return 43;
        if (!gate.observe(r,now+std::chrono::milliseconds(750)) || gate.samples()!=4) return 44;
        auto drift=r;drift.start.x+=0.6;drift.proposedWidth+=0.6;drift.gap+=0.6;
        if (gate.observe(drift,now+std::chrono::milliseconds(800)) || gate.samples()!=1) return 45;
        if (gate.observe({},now+std::chrono::seconds(1)) || gate.samples()) return 46;
        return 0;
    }
    if (scenario=="left-gap") {
        auto gap=leftTaskGap({240,0,136,48},{88,4,40,40},{0,0,400,48});
        if (!gap || gap->x!=128 || gap->width!=112 || gap->height!=48) return 47;
        if (leftTaskGap({240,0,136,48},{220,4,40,40},{0,0,400,48}) ||
            leftTaskGap({240,0,136,48},{88,50,40,40},{0,0,400,48})) return 48;
        GapReading a{{240,0,136,48},{88,4,40,40},240,0,48,112,112,1,GapSide::leftOfWeather};
        auto b=a;b.side=GapSide::rightOfWeather;
        return a.valid() && !a.matches(b)?0:49;
    }
    if (scenario=="gap") {
        auto gap=clearGap({0,4,136,40},{240,4,48,40},{0,0,136,48},{0,0,320,48});
        if (!gap || gap->x!=136 || gap->width!=104 || gap->height!=48) return 20;
        if (clearGap({100,4,136,40},{0,4,48,40},{0,0,136,48},{0,0,320,48}) ||
            clearGap({0,4,136,40},{120,4,48,40},{0,0,136,48},{0,0,320,48}) ||
            clearGap({0,4,136,40},{240,50,48,40},{0,0,136,48},{0,0,320,48})) return 21;
        auto plan=panelPlan({4,4,136,40},{240,4,48,40},{0,0,136,48});
        if (!plan || plan->gap!=100 || plan->width!=240 ||
            panelPlan({0,4,136,40},{120,4,48,40},{0,0,136,48})) return 32;
        auto clipped=intersect(*gap,{150,0,40,48});
        return clipped && clipped->x==150 && clipped->width==40?0:22;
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
    if (argc==2 && std::string_view(argv[1])=="placement") {
        Box button{-12,0,216,48}, weather{4,4,136,40};
        auto right=besideWeather(button,weather,42,18);
        if (!right || right->x!=146 || right->y!=15 || !fits(*right,button)) return 11;
        if (besideWeather({0,0,152,48},weather,42,18)) return 12;
        if (besideWeather(button,weather,42,64) || besideWeather(button,weather,0,18)) return 13;
        auto centered=besideWeather({-32,0,216,48},{8,4,136,40},36,16);
        if (!centered || centered->x!=148 ||
            besideWeather({-32,0,216,48},{8,4,136,40},39,16)) return 15;
        auto rich=richPeerRegion(button,weather);
        if (!rich || rich->x!=146 || rich->width!=58 || rich->height!=48 ||
            rich->x+rich->width!=button.x+button.width ||
            richPeerRegion({0,0,146,48},{4,4,136,40}) ||
            richPeerRegion({0,0,145,48},{4,4,136,40})) return 16;
        weather.x=120;
        if (besideWeather(button,weather,42,18)) return 14;
        return 0;
    }
    Stability gate;
    WeatherSample sample{216,48,152,48,136,40,2,0,0,2,2};
    if (gate.observe({})!=Readiness::waiting) return 1;
    for (int i=0; i<3; ++i) if (gate.observe(sample)!=Readiness::measuring) return 2;
    sample.gridWidth+=1;
    for (int i=0; i<3; ++i) if (gate.observe(sample)!=Readiness::measuring) return 3;
    if (gate.observe(sample)!=Readiness::ready) return 4;
    ++sample.children;
    if (gate.observe(sample)!=Readiness::measuring) return 5;
    sample.measuredCards=0;
    if (gate.observe(sample)!=Readiness::waiting) return 6;
    sample.measuredCards=1;
    for (int i=0; i<3; ++i) if (gate.observe(sample)!=Readiness::measuring) return 7;
    sample.width=std::numeric_limits<double>::quiet_NaN();
    if (gate.observe(sample)!=Readiness::waiting) return 8;
    gate.reset();
    std::cout<<"Stable layout requires four consecutive measured samples.\n";
}

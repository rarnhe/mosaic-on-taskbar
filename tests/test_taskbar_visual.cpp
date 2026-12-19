#include "../src/resident/hosts.h"
#include "cross_process.h"
#include <iostream>
#include <string_view>

struct TestScene : taskbar::RenderLayout {
    winrt::Windows::UI::Composition::ContainerVisual root=
        winrt::Windows::UI::Composition::Compositor{}.CreateContainerVisual();
    bool render(taskbar_ipc::Frame const& frame, double width=120) {
        first=3;
        pending={{0,0,width,48,1,false}};
        return draw(root,false,frame);
    }
};
int testCompositionTrack() {
    using namespace taskbar_visual;
    TestScene a,b;
    const auto epoch=Clock::now()-std::chrono::seconds(2);
    taskbar_ipc::Display value{taskbar_ipc::Mode::normal,std::wstring(60,L'W'),L"Info"};
    unsigned request=1;
    double width=120;
    auto paint=[&](){return b.render({{{},{},value},epoch,request},width);};
    if (!paint() || a.render({{value},epoch,request}) || a.screens[0] || !b.screens[0]) return 260;
    auto& track=b.screens[0]->titleTrack();
    auto data=b.screens[0]->titleData();
    auto viewport=track.element(),moving=track.animationTarget();
    if (track.element().Offset().x!=0 || viewport.Size().x!=120 || !viewport.Clip() ||
        !track.scrolling() || track.origin()!=epoch || b.root.Children().Count()!=3) return 261;
    // Immediate reclip on task button growth; geometry and epoch survive.
    width=100;
    if (!paint() || track.element()!=viewport || track.animationTarget()!=moving ||
        track.element().Size().x!=100 || b.screens[0]->titleData()!=data || track.origin()!=epoch ||
        b.root.Opacity()!=1) return 262;
    width=0;
    if (paint() || viewport.Opacity()!=0) return 263;
    width=120;
    if (!paint() || viewport.Opacity()!=1 || b.screens[0]->titleData()!=data ||
        track.origin()!=epoch) return 264;
    a.clear();
    if (!b.screens[0] || b.first!=3) return 367;
    if (!paint() || track.element().Offset().x!=0 || track.origin()!=epoch) return 265;
    ++request;
    value={taskbar_ipc::Mode::mosaic,L"深圳跨屏点阵长文字滚动测试",L""};
    if (!paint() || !b.screens[0]->dotTrack().scrolling()) return 266;
    auto dot=b.screens[0]->dotIdentity();
    width=110;
    if (!paint() || b.screens[0]->dotIdentity()!=dot ||
        b.screens[0]->dotTrack().origin()!=epoch) return 267;
    b.clear();
    return b.root.Children().Count()?268:0;
}
int testNativeDesktop() {
    using namespace taskbar;
    using taskbar_ipc::Mode;
    auto started=std::chrono::steady_clock::now();
    taskbar_ipc::Frame data{{{Mode::normal,L"a",L"g"},{Mode::mosaic,L"z",L""},
        {Mode::mosaic,L"v",L""},{Mode::mosaic,L"h",L""},
        {Mode::mosaic,L"dd",L""},{Mode::mosaic,L"hh",L""}},started,1};
    struct Parents {
        HWND windows[3]{};
        ~Parents(){for(auto h:windows) if(h) DestroyWindow(h);}
    } parents;
    winrt::Windows::UI::Composition::Compositor compositor;
    std::array<DesktopSurface,3> hosts;
    for (unsigned i=0;i<3;++i) {
        auto& h=parents.windows[i];
        h=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1920,48,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        winrt::check_bool(h!=nullptr);
        double x=i==0?-3000:i==1?-1920:0,y=i==0?1872:1032,w=i==0?1080:1920;
        Bar bar{reinterpret_cast<uintptr_t>(h),10+i,{x,y,w,48},i==2,i,GetCurrentThreadId(),GetCurrentProcessId()};
        auto& surface=hosts[i];
        surface.attach(bar,compositor);
        layout::Box start{x+w/2-120,y,45,48};
        auto slots=nativeSections(bar,1,true,{start,{},{{x+w-180,y,180,48}}});
        if (slots.size()!=2 || slots[1].along+slots[1].length>w-180) return 401;
        if (!surface.paint(bar,1,true,slots,data,false) || surface.layout.visibleMask!=3 ||
            surface.layout.first!=2*i+1 || !surface.owns(h)) return 402;
        auto region=CreateRectRgn(0,0,0,0);
        if (!region) return 408;
        bool safe=GetWindowRgn(surface.child,region)!=ERROR && PtInRegion(region,10,20) &&
            !PtInRegion(region,int(w/2),20) && !PtInRegion(region,int(w)-10,20);
        DeleteObject(region);
        if (!safe) return 409;
        if (!surface.layout.screens[1]->dotIdentity()) return 403;
    }
    if (std::chrono::steady_clock::now()-started>=std::chrono::seconds(2)) return 404;
    auto& s=hosts[1];
    auto id=s.layout.screens[1]->dotIdentity();
    RenderLayout measured;
    measured.pending=s.layout.pending;
    measured.pending[0].length-=24;
    if (!s.paint(s.bar,1,true,measured.pending,data,false) || s.layout.pending!=measured.pending ||
        s.layout.screens[1]->dotIdentity()!=id) return 405;
    if (s.paint(s.bar,1,true,{},data,false) || s.layout.visibleMask) return 406;
    for (double dpi:{1.,1.25,1.5,2.,1.}) {
        auto bar=s.bar;
        bar.client.height=48*dpi;
        auto areas=nativeSections(bar,dpi,true,{{-1200,1032,45,48}});
        if (areas.size()!=2 || !s.paint(bar,dpi,true,areas,data,false) ||
            s.root.Scale().x!=float(dpi) || s.layout.pending[0].rows()!=mosaic::gridRows(48*dpi)) return 421;
    }
    if (!watcher::obstacle(L"WidgetsButton",UIA_CustomControlTypeId) ||
        watcher::obstacle(L"RootGrid",UIA_ButtonControlTypeId) ||
        !watcher::obstacle(L"",UIA_CheckBoxControlTypeId)) return 422;
    auto left=nativeSections(s.bar,1,false,{{-1920,1032,45,48},{-1875,1032,200,48}});
    if (left.size()!=1 || left.front().along!=245) return 407;
    return 0;
}
int testCompositionMixedTrack() {
    using namespace taskbar_visual;
    auto host=comp::Compositor{}.CreateContainerVisual();
    Screen screen(host);
    const taskbar::Section vertical{0,0,88,48,1.5,true};
    const auto epoch=Clock::now()-std::chrono::seconds(1);
    if (!screen.draw(vertical,{taskbar_ipc::Mode::normal,L"ABCDEFGHIJKLMNO",L"状态"},false,epoch) ||
        screen.titleTrack().element().Offset().y!=0 ||
        screen.titleTrack().element().Size().y!=88 || !screen.titleTrack().scrolling()) return 271;
    if (!screen.draw(vertical,{taskbar_ipc::Mode::mosaic,L"混合屏幕跨屏点阵",L""},false,epoch) ||
        screen.dotTrack().element().Offset().y!=0 || !screen.dotTrack().scrolling() ||
        screen.dotTrack().origin()!=epoch) return 272;
    screen.hide();
    if (screen.dotTrack().element().Opacity()!=0) return 273;
    return 0;
}
int testCompositionEmoji() {
    using namespace taskbar_visual;
    // Segoe UI Emoji's standard smiling face has COLR/CPAL layers on Windows.
    // Validate real nonempty curves and distinct palette colors, not just
    // that a shape exists or that a Unicode surrogate was accepted.
    for (bool up:{false,true}) for (bool mixed:{false,true}) {
        auto plan=outline::build(L"A😄中",true,up,mixed);
        std::vector<winrt::Windows::UI::Color> colors;
        for (auto const& layer:plan.layers) {
            UINT32 figures{};winrt::check_hresult(layer.path->GetFigureCount(&figures));
            if (!figures) return 320;
            if (layer.color && std::find(colors.begin(),colors.end(),*layer.color)==colors.end())
                colors.push_back(*layer.color);
        }
        if (colors.size()<2 || plan.cells!=3 || plan.width<=0 || plan.height<=0) {
            std::cerr<<"Emoji color layers="<<plan.layers.size()<<" distinct colors="<<colors.size()<<"\n";
            return 321;
        }
    }
    TestScene state;
    taskbar_ipc::Display value{taskbar_ipc::Mode::normal,L"😄",L""};
    auto step=[&]{return state.render({{{},{},value},{},1});};
    for(int i=0;i<5;++i) step();
    if (!step() || !state.screens[0]) return 322;
    auto& screen=*state.screens[0];
    auto data=screen.titleData();
    if (!data || data->plan.layers.size()<2 ||
        screen.titleTrack().element().Opacity()!=1 || screen.dotTrack().element().Opacity()!=0) return 323;
    auto normal=screen.titleTrack().animationTarget().Children();
    auto copy=screen.titleTrack().duplicate().as<comp::ShapeVisual>();
    if (copy.Shapes().Size()!=data->plan.layers.size()+1) return 324;
    auto first=copy.Shapes().GetAt(1).as<comp::CompositionSpriteShape>();
    value.mode=taskbar_ipc::Mode::mosaic;
    if (!step() || screen.titleTrack().element().Opacity()!=0 ||
        screen.messageTrack().element().Opacity()!=0 || screen.dotTrack().element().Opacity()!=1 ||
        !screen.dotIdentity()) return 325;
    auto dots=screen.dotIdentity();
    value.mode=taskbar_ipc::Mode::normal;
    if (!step() || screen.titleData()!=data || screen.dotIdentity()!=dots ||
        screen.dotTrack().element().Opacity()!=0 || screen.titleTrack().element().Opacity()!=1) return 326;
    if (screen.titleTrack().duplicate().as<comp::ShapeVisual>().Shapes().GetAt(1)!=first) return 327;
    NormalVisual rows(state.root.Compositor());
    if (!rows.configure(L"😄",L"😄",false,false) || rows.title.element().Shapes().Size()<3 ||
        rows.message.element().Shapes().Size()<3) return 328;
    auto layer=rows.title.element().Shapes().GetAt(1).as<comp::CompositionSpriteShape>();
    auto before=layer.FillBrush().as<comp::CompositionColorBrush>().Color();
    auto duplicate=rows.title.copy().Shapes().GetAt(1).as<comp::CompositionSpriteShape>();
    if (duplicate.Geometry()!=layer.Geometry() || duplicate.FillBrush()!=layer.FillBrush()) return 329;
    if (!rows.configure(L"😄",L"😄",true,false) ||
        rows.title.element().Shapes().GetAt(1)!=layer ||
        (data->plan.layers.front().color && layer.FillBrush().as<comp::CompositionColorBrush>().Color()!=before)) return 330;
    state.clear();return 0;
}
int testCompositionNormal() {
    using namespace taskbar_visual;
    auto o=outline::build(L"O",true,false,false);
    UINT32 figures{};
    winrt::check_hresult(o.path->GetFigureCount(&figures));
    float area=0;
    winrt::check_hresult(o.path->ComputeArea(nullptr,0.01f,&area));
    auto ink=outline::inkBounds(o.path);
    if (figures<2 || area<=0 || area>=(ink.right-ink.left)*(ink.bottom-ink.top) ||
        o.width<=0 || o.height<=0) return 240;
    auto combined=outline::build(L"e\u0301",true,false,true);
    auto precomposed=outline::build(L"\u00e9",true,false,true);
    winrt::check_hresult(combined.path->GetFigureCount(&figures));
    if (combined.cells!=1 || combined.width!=18 || combined.height!=18 ||
        !figures || precomposed.cells!=1) {
        std::cerr<<"Combining cells: "<<combined.cells<<" figures: "<<figures<<"\n";
        return 241;
    }
    auto whole=outline::build(L"A中🌈",true,false,false);
    auto cells=outline::build(L"A中🌈",true,false,true);
    auto upright=outline::build(L"A中🌈",true,true,true);
    if (whole.width<=0 || whole.height<=0 || cells.cells!=3 || cells.width!=54 ||
        upright.height!=54 || upright.width!=18 || upright.cells!=3) return 242;
    auto joined=outline::build(L"👨‍👩‍👧‍👦",true,false,true);
    auto flag=outline::build(L"🇨🇳",true,false,true);
    if (joined.cells!=1 || flag.cells!=1) return 243;
    auto rtl=outline::build(L"العربية",true,false,false);
    winrt::check_hresult(rtl.path->GetFigureCount(&figures));
    if (!figures || rtl.width<=0) return 244;
    auto longText=outline::build(std::wstring(512,L'W'),true,false,false);
    if (longText.width<=2048 || longText.cells!=512) return 245;
    auto spaces=outline::build(L"   ",true,false,false);
    if (spaces.width<=0 || spaces.cells==0) return 246;
    auto host=comp::Compositor{}.CreateContainerVisual();
    NormalVisual normal(host.Compositor());
    host.Children().InsertAtTop(normal.element());
    if (!normal.configure(L"CPU 25% 中文",L"状态",false,false) ||
        normal.title.element().Shapes().Size()!=1 || normal.message.element().Shapes().Size()!=1 ||
        normal.element().Size().y!=normal.title.height()+normal.message.height() ||
        host.Children().Count()!=1) return 248;
    auto first=normal.title.element().Shapes().GetAt(0).as<comp::CompositionSpriteShape>();
    auto twin=normal.title.copy().Shapes().GetAt(0).as<comp::CompositionSpriteShape>();
    if (first==twin || first.Geometry()!=twin.Geometry() || first.FillBrush()!=twin.FillBrush()) return 249;
    auto old=normal.title.data();
    if (!normal.configure(L"CPU 25% 中文",L"状态",true,false) ||
        normal.title.data()!=old || normal.title.element().Shapes().GetAt(0)!=first ||
        first.FillBrush().as<comp::CompositionColorBrush>().Color().R!=0) return 250;
    if (!normal.configure(L"A中🌈",L"状态",false,true,true) ||
        normal.title.height()!=54 || normal.message.element().Offset().x!=18) return 251;
    if (!normal.configure(L"单行",L"",false,false) || normal.message.element().Opacity()!=0 ||
        normal.message.element().Shapes().Size()!=0) return 252;
    if (normal.configure(L"",L"",false,false) || normal.element().Opacity()!=0) return 253;

    return host.Children().Count()!=1?254:0;
}
int testMosaicEmoji() {
    using namespace taskbar_visual;
    using mosaic::DotColor;
    const auto yellow=mosaic::fixedColor(255,205,48),black=mosaic::fixedColor(0,0,0);
    // Synthetic overlapping opaque/transparent layers, including black.
    mosaic::PalettePixel pixels[4]{};
    for (auto& p:pixels) p.over(yellow,255);
    pixels[0].over(black,255);pixels[1].over(black,220);
    pixels[2].over(black,32);
    const auto votes=mosaic::sampleColors(pixels,2,2,2,{3,3},2);
    if (votes!=std::vector<DotColor>{black,yellow,black,yellow}) return 340;
    const auto plain=mosaic::encodeColored(L"深圳 ABC",13);
    if (!plain.colors.empty() || plain.data!=mosaic::encodeAlpha(L"深圳 ABC",13)) return 341;
    // Use the system font's actual palette (no hard-coded emoji RGB).
    auto color=mosaic::encodeColored(L"A😄中",13,false,true);
    auto vertical=mosaic::encodeColored(L"A😄中",13,true,true);
    if (color.data.size()!=42 || vertical.data.size()!=42 ||
        color.colors.empty() || color.colors.size()!=vertical.colors.size()) return 342;
    std::map<std::pair<size_t,unsigned>,DotColor> expected,actual;
    std::map<DotColor,unsigned> palette;
    for (auto const& dot:color.colors) {
        if (dot.along<14 || dot.along>=27 || dot.cross>=13 || !dot.color ||
            !(color.data[dot.along]&(mosaic::Column{1}<<dot.cross))) return 343;
        if (!expected.emplace(std::pair<size_t,unsigned>{14+dot.cross,unsigned(dot.along-14)},dot.color).second)
            return 344;
        ++palette[dot.color];
    }
    for (auto const& dot:vertical.colors) {
        if (dot.along>=vertical.data.size() || dot.cross>=13 ||
            !(vertical.data[dot.along]&(mosaic::Column{1}<<dot.cross)) ||
            !actual.emplace(std::pair<size_t,unsigned>{dot.along,dot.cross},dot.color).second) return 345;
    }
    if (palette.size()<2 || expected!=actual) {
        std::cerr<<"Mosaic emoji palette count="<<palette.size()<<" colored dots="<<color.colors.size()<<"\n";
        return 346;
    }
    // Common variation selector, regional pair and joined sequences remain
    // single square glyphs, not extra invisible scalar cells.
    if (mosaic::encodeColored(L"❤️",13,false,true).data.size()!=14 ||
        mosaic::encodeColored(L"🇨🇳",13,false,true).data.size()!=14 ||
        mosaic::encodeColored(L"👨‍👩‍👧‍👦",13,false,true).data.size()!=14) return 347;
    auto mixed=mosaic::rasterFor(L"A😄中",13,false,true);
    if (mixed->accents.size()!=2) return 358;
    for (unsigned i=0;i<2;++i) ++palette[mosaic::accent(mixed->accents[i],0,i,false).color];
    for (bool up:{false,true}) for (double scale:{1.0,1.25,1.5,2.0}) {
        auto r=mosaic::rasterFor(L"A😄中",13,up,true);
        auto layers=dotLayers(*r,scale,up);
        unsigned total=0,lit=0;
        for (auto col:r->data) for (unsigned y=0;y<13;++y)
            if (col&(mosaic::Column{1}<<y)) ++lit;
        if (layers.size()!=palette.size()+1 || layers.front().color!=0) return 348;
        for (auto const& layer:layers) {
            UINT32 count=0;float area=0;
            winrt::check_hresult(layer.path->GetFigureCount(&count));
            winrt::check_hresult(layer.path->ComputeArea(nullptr,0.01f,&area));
            if (layer.color && count!=palette[layer.color]) return 349;
            if (std::abs(area-count*4/(scale*scale))>0.1) return 350;
            total+=count;
        }
        if (lit!=total) return 351;
    }
    auto host=comp::Compositor{}.CreateContainerVisual();
    MosaicVisual visual(host.Compositor());
    if (!visual.configure(L"A😄中",13,1,false,true) ||
        visual.element().Shapes().Size()!=palette.size()+1 || visual.element().Size().y!=38) return 353;
    auto original=visual.element().Shapes();
    auto duplicate=visual.copy();
    auto identity=visual.identity();
    for (uint32_t i=0;i<original.Size();++i) {
        auto a=original.GetAt(i).as<comp::CompositionSpriteShape>();
        auto b=duplicate.Shapes().GetAt(i).as<comp::CompositionSpriteShape>();
        if (a==b || a.Geometry()!=b.Geometry() || a.FillBrush()!=b.FillBrush()) return 354;
        auto c=a.FillBrush().as<comp::CompositionColorBrush>().Color();
        if (i && !palette.contains(mosaic::fixedColor(c.R,c.G,c.B))) return 355;
    }
    // Only the default foreground changes; palette brushes are preserved.
    auto fixed=original.GetAt(1).as<comp::CompositionSpriteShape>().FillBrush().as<comp::CompositionColorBrush>();
    auto before=fixed.Color();
    if (!visual.configure(L"A😄中",13,1,false,true,{255,0,0,0}) ||
        visual.identity()!=identity || fixed.Color()!=before ||
        original.GetAt(0).as<comp::CompositionSpriteShape>().FillBrush().as<comp::CompositionColorBrush>().Color().R!=0)
        return 356;
    if (!visual.configure(L"普通文字",13,1,false,true) ||
        visual.element().Shapes().Size()<2 || visual.identity()==identity) return 357;
    return 0;
}
int testCompositionMosaic() {
    using namespace taskbar_visual;
    const mosaic::Columns dots{1,2,0,4};
    for (bool up:{false,true}) for (double scale:{1.0,1.25,1.5,2.0}) {
        auto path=dotGeometry(dots,3,scale,up);
        UINT32 count=0;
        winrt::check_hresult(path->GetFigureCount(&count));
        if (count!=3) return 230;
        D2D1_RECT_F box{};
        winrt::check_hresult(path->GetBounds(nullptr,&box));
        if (std::abs(box.right-(up?8:11)/scale)>0.01 ||
            std::abs(box.bottom-(up?11:8)/scale)>0.01) return 231;
        float area=0;
        winrt::check_hresult(path->ComputeArea(nullptr,0.01f,&area));
        if (std::abs(area-12/(scale*scale))>0.02) return 232;
        auto source=winrt::make<GeometrySource>(path);
        auto native=source.as<MosaicGeometryInterop>();
        winrt::com_ptr<ID2D1Geometry> clone;
        auto factory=geometryFactory();
        winrt::check_hresult(native->TryGetGeometryUsingFactory(factory.get(),clone.put()));
        D2D1_RECT_F other{};
        winrt::check_hresult(clone->GetBounds(nullptr,&other));
        if (std::abs(other.right-box.right)>0.01 || std::abs(other.bottom-box.bottom)>0.01) return 233;
    }
    auto host=comp::Compositor{}.CreateContainerVisual();
    auto root=host;
    MosaicVisual mosaic(root.Compositor());
    root.Children().InsertAtTop(mosaic.element());
    if (!mosaic.configure(L"深圳鬱龍 ABC",13,1,false,false) ||
        mosaic.element().Shapes().Size()<2 || mosaic.element().Size().y!=38 ||
        mosaic.columns()==0 || host.Children().Count()!=1) return 235;
    auto shape=mosaic.element().Shapes().GetAt(0);
    if (!mosaic.configure(L"深圳鬱龍 ABC",13,1,false,false) ||
        mosaic.element().Shapes().GetAt(0)!=shape) return 236;
    if (!mosaic.configure(L"深圳鬱龍 ABC",13,1.25,true,false) ||
        std::abs(mosaic.element().Size().x-30.4)>0.01 ||
        mosaic.element().Shapes().GetAt(0)==shape) return 237;
    root.Opacity(1);
    if (mosaic.configure(L"",13,1,false,false) || mosaic.element().Opacity()!=0) return 238;

    return host.Children().Count()!=1?239:0;
}
int testTaskbarLifecycle(bool dots) {
    using namespace taskbar;
    Bar bar{1,10,{0,0,320,48},true};
    Controls controls{{},{160,0,40,48},{{280,0,40,48}}};
    TestScene state;
    const auto epoch=std::chrono::steady_clock::now()-std::chrono::seconds(1);
    const auto value=dots?taskbar_ipc::Display{taskbar_ipc::Mode::mosaic,
        L"任务栏完全独立显示跨屏点阵滚动测试长文字无需开始按钮",L""}:
        taskbar_ipc::Display{taskbar_ipc::Mode::normal,
        L"Normal without StartButton, independent taskbar host and long desktop track",L"OK"};
    auto step=[&] {
        state.first=1;
        state.pending=nativeSections(bar,1,true,controls);
        return state.draw(state.root,false,{{value},epoch,1});
    };
    if (!step() || state.pending.size()!=2 || state.pending[0].length!=160) return 282;
    auto& track=dots?state.screens[0]->dotTrack():state.screens[0]->titleTrack();
    auto first=track.element();
    auto shape=state.screens[0]->dotIdentity();auto data=state.screens[0]->titleData();
    if (!track.scrolling() || track.origin()!=epoch) return 283;
    bar.startRect={120,0,40,48};
    if (!step() || state.pending[0].length!=120 || track.element()!=first) return 284;
    controls.occupied.push_back({0,0,320,48});
    if (step() || state.root.Opacity()!=0) return 287;
    controls.occupied.pop_back();
    if (!step() || state.root.Opacity()!=1 || track.origin()!=epoch ||
        (dots?state.screens[0]->dotIdentity()!=shape:state.screens[0]->titleData()!=data)) return 288;
    state.clear();state.clear();
    if (state.root.Children().Count()) return 289;
    return step()?0:290;
}
int testTaskbarOccupancy() {
    using namespace taskbar;
    using taskbar_ipc::Mode;
    TestScene state;
    auto root=state.root;
    Bar bar{1,10,{0,0,320,48},true};
    Controls controls{{100,0,40,48},{140,0,80,48},{{280,0,40,48}}};
    auto value=taskbar_ipc::Display{Mode::normal,L"CPU",L"25%"};
    auto dots=taskbar_ipc::Display{Mode::mosaic,L"ABC",L""};
    auto send=[&](std::vector<taskbar_ipc::Display> items) {
        state.first=1;
        state.pending=nativeSections(bar,1,true,controls);
        return state.draw(root,false,{std::move(items),{},2});
    };
    controls.occupied.push_back({0,0,64,48});
    if (!send({value,dots}) || state.pending[0].along!=64 || state.pending[0].length!=36 ||
        state.pending[1].along!=220 || state.pending[1].length!=60) return 295;
    controls.occupied.pop_back();
    if (!send({value,dots,dots}) || state.visibleMask!=3 || state.pending[0].along!=0 ||
        state.pending[0].length!=100 || !state.screens[1] || !state.screens[1]->dotIdentity() ||
        state.screens[0]->titleTrack().element().Opacity()!=1) return 360;
    if (!send({dots,dots}) || state.visibleMask!=3 || !state.screens[0]->dotIdentity() ||
        state.screens[0]->titleTrack().element().Opacity()!=0) return 361;
    if (!send({{},dots}) || state.visibleMask!=2 ||
        state.screens[0]->dotTrack().element().Opacity()!=0) return 362;
    if (!send({value}) || state.visibleMask!=1 ||
        state.screens[1]->dotTrack().element().Opacity()!=0) return 363;
    if (send({{},{},dots}) || root.Opacity()!=0) return 364;
    return 0;
}
int testTaskbarVertical() {
    using namespace taskbar;
    TestScene state;
    Bar bar{1,10,{0,0,48,320},true};
    Controls controls{{},{0,120,48,40},{{0,280,48,40}}};
    const auto epoch=std::chrono::steady_clock::now()-std::chrono::seconds(2);
    taskbar_ipc::Display value{taskbar_ipc::Mode::normal,L"ABCDEFGHIJKLMNOPQRSTUVWXYZ",L"深圳"};
    bool centered=true;
    auto step=[&]{
        state.first=1;
        state.pending=nativeSections(bar,1,centered,controls);
        return state.draw(state.root,false,{{value},epoch,centered?1u:2u});
    };
    if (!step() || state.pending.size()!=2 || !state.pending[0].vertical ||
        state.pending[0].length!=120 || state.pending[1].along!=160 ||
        state.screens[0]->titleTrack().element().Offset().y!=0 ||
        !state.screens[0]->titleTrack().scrolling()) return 301;
    auto root=state.root;
    value={taskbar_ipc::Mode::mosaic,L"深圳天气晴朗点阵垂直滚动测试",L""};
    if (!step() || state.root!=root || !state.screens[0]->dotTrack().scrolling()) return 302;
    const auto clip=state.screens[0]->dotTrack().element();
    if (clip.Size().x!=38 || clip.Offset().x!=5 || clip.Offset().y!=0 || clip.Size().y!=119 ||
        state.screens[0]->dotTrack().element().Offset().y!=0) return 303;
    centered=false;controls.list.y=0;
    if (!step() || state.pending.front().along!=40 || state.pending.front().length!=240 ||
        state.screens[0]->dotTrack().element()!=clip || clip.Offset().y!=40 ||
        state.screens[0]->dotTrack().origin()!=epoch) return 304;
    return 0;
}
int testRaster() {
    auto geometry=taskbar_visual::dotGeometry({1,0,512},10,2,false);
    UINT32 figures{};winrt::check_hresult(geometry->GetFigureCount(&figures));
    D2D1_RECT_F bounds{};winrt::check_hresult(geometry->GetBounds(nullptr,&bounds));
    if (figures!=2 || bounds.right!=4 || bounds.bottom!=14.5) return 146;
    auto a=mosaic::encodeAlpha(L"A",22),b=mosaic::encodeAlpha(L"你好",22);
    auto lit=[](auto const& cols){return std::any_of(cols.begin(),cols.end(),[](auto c){return c!=0;});};
    if (a.empty() || b.empty() || !lit(a) || !lit(b) || !mosaic::encodeAlpha(L"",22).empty()) return 40;
    for (auto c:b) if (c>>22) return 41;
    auto complex=mosaic::encodeAlpha(L"繁體鬱龍",22);
    if (!lit(complex) || complex.size()!=92 ||
        !mosaic::encodeAlpha(L"",22).empty() || lit(mosaic::encodeAlpha(L" ",22))) return 148;
    for (auto c:complex) if (c>>22) return 149;
    auto repeated=mosaic::encodeAlpha(L"龍龍",22);
    if (!std::equal(repeated.begin(),repeated.begin()+22,repeated.begin()+23)) return 150;
    auto stroke=mosaic::encodeAlpha(L"一",22);
    if (!lit(stroke) || std::any_of(stroke.begin(),stroke.end(),[](auto col){return col==0x3fffffu;})) return 151;
    return 0;
}
int benchmark() {
    using namespace taskbar_visual;
    using taskbar_ipc::Mode;
    Scene a{{Mode::mosaic,L"繁體鬱龍😄",L""},13,123,1,false,false};
    Scene b{{Mode::normal,L"今日天气",L"晴朗"},13,123,1,false,false};
    auto start=Clock::now();
    auto dots=prepare(a);
    auto outlineScene=prepare(b);
    auto cold=Clock::now();
    auto other=a;
    other.rows=20;
    if (!dots.dots || dots.layers.empty() || !outlineScene.title || !outlineScene.message ||
        prepare(other).dots==dots.dots) return 601;
    auto warm=Clock::now();
    for (int i=0;i<100;++i) {
        a.seed++;
        if (prepare(a).dots!=dots.dots || prepare(b).title!=outlineScene.title) return 602;
    }
    auto end=Clock::now();
    std::cout<<"Scene pair cold_us="<<std::chrono::duration_cast<std::chrono::microseconds>(cold-start).count()
             <<" warm_mean_us="<<std::chrono::duration<double,std::micro>(end-warm).count()/100<<std::endl;
    for (int i=0;i<16;++i) mosaic::rasterFor(std::to_wstring(i),13,false,false);
    if (prepare(a).dots==dots.dots) return 603;
    return 0;
}
int main(int argc,char** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    try {
        const std::string_view scenario=argc==2?argv[1]:"";
        if (argc==3 && std::string_view(argv[1])=="resident") return fixture::run(argv[2]);
        if (scenario=="cross-process") return fixture::test();
        if (scenario=="stop") return resident::singleInstance({launcher_cli::Action::stop},[]{return 1;});
        taskbar_visual::Dispatcher queue;
        if (scenario=="benchmark-loop") {
            const auto end=GetTickCount64()+60000;
            while (GetTickCount64()<end) {
                if (int code=benchmark()) return code;
                Sleep(250);
            }
            return 0;
        }
        if (scenario=="benchmark") return benchmark();
        if (scenario=="native-desktop") return testNativeDesktop();
        const int result=scenario=="mosaic-emoji"?testMosaicEmoji():
                         scenario=="composition-emoji"?testCompositionEmoji():
                         scenario=="composition-track"?testCompositionTrack():
                         scenario=="composition-mixed-track"?testCompositionMixedTrack():
                         scenario=="composition-normal"?testCompositionNormal():
                         scenario=="composition-mosaic"?testCompositionMosaic():
                         scenario=="taskbar-local-normal"?testTaskbarLifecycle(false):
                         scenario=="taskbar-local-mosaic"?testTaskbarLifecycle(true):
                         scenario=="taskbar"?testTaskbarOccupancy():
                         scenario=="vertical"?testTaskbarVertical():
                         scenario=="raster"?testRaster():1;
        if (result) std::cerr<<"Taskbar display assertion "<<result<<" failed\n";
        return result;
    } catch (winrt::hresult_error const& e) {
        std::wcerr<<L"Composition host: "<<std::hex<<e.code().value<<L" "<<e.message().c_str()<<L"\n";return 3;
    } catch (std::exception const& e) {std::cerr<<e.what()<<"\n";return 4;}
}

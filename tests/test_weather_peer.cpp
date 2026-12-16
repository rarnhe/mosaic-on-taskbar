#include "../src/ui/taskbar/layer.h"
#include "../src/ui/shared/display.h"
#include "../src/ui/shared/native_peer.h"
#include "../src/ui/watcher/discovery.h"
#include "../src/ui/watcher/gap_overlay.h"
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include <iostream>
#include <string_view>

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
Canvas trackOf(FrameworkElement const& viewport) {
    return viewport.as<Canvas>().Children().GetAt(0).as<Canvas>();
}
TextBlock rowText(display::Screen const& screen,size_t index,uint32_t copy=0) {
    return trackOf(screen.elements().at(index)).Children().GetAt(copy).as<TextBlock>();
}
struct Fixture {
    HWND window{};
    Hosting::DesktopWindowXamlSource island;
    Grid root,button,panel,weather,start;
    TextBlock title,message;
    explicit Fixture(bool withWeather=true) {
        window=CreateWindowExW(0,L"STATIC",L"Weather_Start XAML layout test",WS_POPUP,0,0,400,80,
                              nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        winrt::check_bool(window!=nullptr);
        auto native=island.as<IDesktopWindowXamlSourceNative>();
        winrt::check_hresult(native->AttachToWindow(window));
        HWND child{};
        winrt::check_hresult(native->get_WindowHandle(&child));
        winrt::check_bool(SetWindowPos(child,nullptr,0,0,400,80,SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW));
        root.Width(320); root.Height(48);
        button.Width(272); button.Height(48); button.HorizontalAlignment(HorizontalAlignment::Left);
        start.Name(L"LaunchListButton"); Automation::AutomationProperties::SetAutomationId(start,L"StartButton"); start.Width(48); start.Height(40);
        start.HorizontalAlignment(HorizontalAlignment::Right);
        panel.Name(L"ExperienceToggleButtonRootPanel"); panel.Width(136);
        panel.HorizontalAlignment(HorizontalAlignment::Left);
        weather.Name(L"AugmentedEntryPointContentGrid"); weather.Width(136); weather.Height(40);
        weather.HorizontalAlignment(HorizontalAlignment::Left);
        StackPanel stack;
        title.Text(L"23°C"); title.FontSize(14); title.Foreground(Media::SolidColorBrush({255,255,255,255}));
        message.Text(L"Sunny"); message.FontSize(11); message.Foreground(Media::SolidColorBrush({255,160,160,160}));
        stack.Children().Append(title); stack.Children().Append(message);
        weather.Children().Append(stack);
        panel.Children().Append(weather); button.Children().Append(panel);
        if (withWeather) {
            root.Children().Append(button); root.Children().Append(start);
        }
        island.Content(root);
        layoutAt(320);
    }
    ~Fixture() { island.Close(); DestroyWindow(window); }
    void layoutAt(float width) {
        root.Width(width); root.Measure({width,48}); root.Arrange({0,0,width,48}); root.UpdateLayout();
    }
};
void dumpScreen(display::Screen const& screen,watcher::Region const& region) {
    std::wcerr<<L"Screen "<<screen.status()<<L" area="<<region.area.x<<L","<<region.area.y<<L","<<region.area.width<<L","<<region.area.height<<L" elements="<<screen.elements().size()<<L"\n";
    for (auto const& e:screen.elements()) {
        auto b=watcher::bounds(e,region.host);
        std::wcerr<<L"Peer "<<winrt::get_class_name(e).c_str()<<L" requested="<<e.Width()<<L"x"<<e.Height()
            <<L" desired="<<e.DesiredSize().Width<<L"x"<<e.DesiredSize().Height<<L" actual="<<e.ActualWidth()<<L"x"<<e.ActualHeight()
            <<L" bounds="<<b.x<<L","<<b.y<<L","<<b.width<<L","<<b.height<<L" opacity="<<e.Opacity()<<L"\n";
    }
}
int testCompositionTrack() {
    using namespace taskbar_visual;
    Fixture left(false),right(false);
    for (auto* f:{&left,&right}) {
        f->start.Width(200);f->root.Children().Append(f->start);f->layoutAt(320);
    }
    taskbar::CompositionState a,b;
    const auto epoch=Clock::now()-std::chrono::seconds(2);
    weather_ipc::Display value{weather_ipc::Mode::normal,std::wstring(60,L'W'),L"Info"};
    auto paint=[&](Fixture& f,taskbar::CompositionState& state,double x) {
        f.layoutAt(320);
        auto view=taskbar::measure(f.root);
        view.map=taskbar::Mapping{nullptr,{x,0,320,48},x,0,1,x==0};
        return state.render(f.root,view,value,0.1,epoch);
    };
    for (int i=0;i<6;++i) {paint(right,b,0);paint(left,a,-320);}
    if (!paint(right,b,0) || !paint(left,a,-320) || a.plan.length!=240 || b.plan.length!=240 ||
        a.screens.size()!=1 || b.screens.size()!=1) return 260;
    auto& track=b.screens[0]->titleTrack();
    auto data=b.screens[0]->titleData();
    auto viewport=track.element(),moving=track.animationTarget();
    if (track.logical().Offset().x!=-120 || viewport.Size().x!=120 || !viewport.Clip() ||
        !track.scrolling() || track.origin()!=epoch || right.root.Children().Size()!=1) return 261;
    // Immediate reclip on task button growth; geometry and epoch survive.
    right.start.Width(220);
    if (!paint(right,b,0) || track.element()!=viewport || track.animationTarget()!=moving ||
        track.element().Size().x!=100 || b.screens[0]->titleData()!=data || track.origin()!=epoch ||
        b.layer.element().Opacity()!=1) return 262;
    right.start.Width(320);
    if (paint(right,b,0) || viewport.Opacity()!=0) return 263;
    right.start.Width(200);
    if (!paint(right,b,0) || viewport.Opacity()!=1 || b.screens[0]->titleData()!=data ||
        track.origin()!=epoch) return 264;
    a.clear();
    if (!paint(right,b,0) || track.logical().Offset().x!=0 || track.origin()!=epoch) return 265;
    value={weather_ipc::Mode::mosaic,L"深圳跨屏点阵长文字滚动测试",L""};
    if (!paint(right,b,0) || !b.screens[0]->dotTrack().scrolling()) return 266;
    auto dot=b.screens[0]->dotIdentity();
    right.start.Width(210);
    if (!paint(right,b,0) || b.screens[0]->dotIdentity()!=dot ||
        b.screens[0]->dotTrack().origin()!=epoch) return 267;
    b.clear();
    return Preview::GetElementChildVisual(right.root) || right.root.Children().Size()!=1?268:0;
}
int testCompositionMixedTrack() {
    using namespace taskbar_visual;
    Fixture f(false);f.root.Children().Append(f.start);f.layoutAt(320);
    Host host;if (!host.ensure(f.root)) return 270;
    Screen screen(host.element());
    taskbar::Band band;int a=0,b=0;
    const taskbar::Section horizontal{0,0,84,48,1,false},vertical{0,0,88,48,1.5,true};
    const auto epoch=Clock::now()-std::chrono::seconds(1);
    band.publish(&a,{-1280,0},{horizontal});
    auto plan=band.publish(&b,{0,0},{vertical});
    const auto& s=plan.local.front();
    if (!screen.draw(s,plan,{weather_ipc::Mode::normal,L"ABCDEFGHIJKLMNO",L"状态"},false,epoch) ||
        screen.titleTrack().logical().Offset().y!=-84 ||
        screen.titleTrack().element().Size().y!=88 || !screen.titleTrack().scrolling()) return 271;
    if (!screen.draw(s,plan,{weather_ipc::Mode::mosaic,L"混合屏幕跨屏点阵",L""},false,epoch) ||
        screen.dotTrack().logical().Offset().y!=-88 || !screen.dotTrack().scrolling() ||
        screen.dotTrack().origin()!=epoch) return 272;
    host.hide();screen.hide();
    if (screen.dotTrack().element().Opacity()!=0) return 273;
    return 0;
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
    Fixture f(false);
    f.root.Children().Append(f.start);f.layoutAt(320);
    Host host;
    if (!host.ensure(f.root)) return 247;
    NormalVisual normal(host.element().Compositor());
    host.element().Children().InsertAtTop(normal.element());
    if (!normal.configure(L"CPU 25% 中文",L"状态",false,false) ||
        normal.title.element().Shapes().Size()!=1 || normal.message.element().Shapes().Size()!=1 ||
        normal.element().Size().y!=normal.title.height()+normal.message.height() ||
        f.root.Children().Size()!=1) return 248;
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
    host.detach();
    return Preview::GetElementChildVisual(f.root) || f.root.Children().Size()!=1?254:0;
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
    Fixture f(false);
    f.root.Children().Append(f.start);f.layoutAt(320);
    Host host;
    if (!host.ensure(f.root)) return 234;
    auto root=host.element();
    MosaicVisual mosaic(root.Compositor());
    root.Children().InsertAtTop(mosaic.element());
    if (!mosaic.configure(L"深圳鬱龍 ABC",13,1,false,false) ||
        mosaic.element().Shapes().Size()!=1 || mosaic.element().Size().y!=38 ||
        mosaic.columns()==0 || f.root.Children().Size()!=1) return 235;
    auto shape=mosaic.element().Shapes().GetAt(0);
    if (!mosaic.configure(L"深圳鬱龍 ABC",13,1,false,false) ||
        mosaic.element().Shapes().GetAt(0)!=shape) return 236;
    if (!mosaic.configure(L"深圳鬱龍 ABC",13,1.25,true,false) ||
        std::abs(mosaic.element().Size().x-30.4)>0.01 ||
        mosaic.element().Shapes().GetAt(0)==shape) return 237;
    root.Opacity(1);
    if (mosaic.configure(L"",13,1,false,false) || mosaic.element().Opacity()!=0) return 238;
    host.detach();
    return Preview::GetElementChildVisual(f.root) || f.root.Children().Size()!=1?239:0;
}
int testCompositionHost() {
    using taskbar_visual::Host;
    using taskbar_visual::Preview;
    Fixture f(false),g(false);
    f.root.Children().Append(f.start);f.layoutAt(320);
    const auto before=watcher::bounds(f.start,f.root);
    const auto count=f.root.Children().Size();
    Host host,duplicate;
    if (!host.ensure(f.root) || !host.intact(f.root)) return 220;
    auto owned=host.element();
    auto compositor=owned.Compositor();
    auto sprite=compositor.CreateSpriteVisual();
    sprite.Size({20,20});
    sprite.Brush(compositor.CreateColorBrush({255,255,255,255}));
    owned.Children().InsertAtTop(sprite);
    owned.Opacity(1);
    if (!host.ensure(f.root) || host.element()!=owned || duplicate.ensure(f.root)) return 221;
    f.layoutAt(400);
    if (!host.ensure(f.root) || owned.Size().x!=400 || owned.Size().y!=48 ||
        owned.Children().Count()!=1 || f.root.Children().Size()!=count) return 222;
    f.layoutAt(320);
    auto after=watcher::bounds(f.start,f.root);
    if (before.x!=after.x || before.width!=after.width) return 223;
    auto foreign=compositor.CreateContainerVisual();
    Preview::SetElementChildVisual(f.root,foreign);
    if (host.ensure(f.root) || Preview::GetElementChildVisual(f.root)!=foreign) return 224;
    host.detach();
    if (Preview::GetElementChildVisual(f.root)!=foreign || owned.Children().Count()!=0) return 225;
    Preview::SetElementChildVisual(f.root,nullptr);
    if (!host.ensure(f.root) || !host.ensure(g.root) || Preview::GetElementChildVisual(f.root) ||
        !host.intact(g.root)) return 226;
    host.hide();
    if (host.element().Opacity()!=0) return 227;
    host.detach();host.detach();
    if (Preview::GetElementChildVisual(g.root) || g.root.Children().Size()!=0 ||
        f.root.Children().Size()!=count) return 228;
    return 0;
}
int testTaskbar() {
    Fixture f;
    f.root.Children().Clear();
    f.root.Name(L"RootGrid");
    Grid filler;filler.Name(L"LayoutPlaceholder");f.root.Children().Append(filler);
    auto place=[&](FrameworkElement const& e,double x,double w) {
        e.HorizontalAlignment(HorizontalAlignment::Left);
        e.Margin({x,0,0,0});e.Width(w);e.Height(40);
        f.root.Children().Append(e);
    };
    place(f.start,100,40);
    Grid app;app.Name(L"TaskListButton");place(app,140,40);
    Button search;search.Opacity(0);place(search,180,20);
    Grid tray;tray.Name(L"SystemTrayFrameGrid");place(tray,280,40);
    f.layoutAt(320);
    auto scan=taskbar::scan(f.root);
    if (scan.host!=f.root || scan.trays.size()!=1 || scan.trays.front()!=tray) {
        std::wcerr<<L"Root scan "<<scan.visited<<L" trays="<<scan.trays.size()<<L" Start id="<<Automation::AutomationProperties::GetAutomationId(f.start).c_str()<<L"\n";
        return 171;
    }
    taskbar::TaskbarState state;
    weather_ipc::Display value{weather_ipc::Mode::normal,L"Title",L"Info"};
    auto step=[&] {
        auto view=taskbar::measure(scan.host);
        auto shown=state.render(scan.host,view,value,0.1);
        std::wcerr<<L"scan start="<<bool(view.native.start)<<L" shown="<<shown<<L" status="<<state.status<<L" gaps:";
        for (auto gap:state.space.available) std::wcerr<<L" "<<gap.first<<L"-"<<gap.last;
        std::wcerr<<L"\n";
        return shown;
    };
    auto settle=[&] {
        for (int i=0;i<7;++i) {step(); f.layoutAt(320);}
        return step();
    };
    if (!settle() || state.space.available!=std::vector<taskbar::Interval>{{0,100},{200,280}}) return 172;
    if (state.plan.local.size()!=2 || state.plan.length!=180 || state.plan.local[1].offset!=100) return 200;
    if (state.screens.size()!=2 || state.screens[0].animated() || state.screens[1].animated() ||
        Canvas::GetLeft(trackOf(state.screens[1].element()))!=-100) return 201;
    auto layer=state.layer.element();
    if (!layer || layer.IsHitTestVisible() || f.root.Children().Size()!=6) return 173;
    Grid widgets;widgets.Name(L"WidgetsButton");place(widgets,0,64);f.layoutAt(320);
    if (step() || layer.Opacity()!=0) return 174;
    value={weather_ipc::Mode::mosaic,L"Hello",L""};
    if (!settle() || state.space.widest()->first!=200 || state.layer.element()!=layer) return 175;
    search.Visibility(Visibility::Collapsed);widgets.Visibility(Visibility::Collapsed);f.layoutAt(320);
    if (!settle() || state.space.available!=std::vector<taskbar::Interval>{{0,100},{180,280}}) return 176;
    state.clear();
    if (f.root.Children().Size()!=6 || f.start.Width()!=40 || app.Width()!=40) return 177;
    f.root.Width(48);f.root.Height(320);
    for (auto const& item:{f.start,app,tray}) {
        auto y=item.Margin().Left;
        item.Margin({0,y,0,0});item.VerticalAlignment(VerticalAlignment::Top);
    }
    value.title=L"竖向任务栏文字滚动";
    bool shown=false;
    for (int i=0;i<9;++i) {
        f.root.Measure({48,320});f.root.Arrange({0,0,48,320});f.root.UpdateLayout();
        shown=state.render(scan.host,taskbar::measure(scan.host),value,0.1);
    }
    if (!shown || !state.vertical || !state.screens.front().animated() ||
        state.space.available!=std::vector<taskbar::Interval>{{0,100},{180,280}}) return 180;
    value={weather_ipc::Mode::normal,L"竖向任务栏文字滚动测试跨越两段空闲区域",L"状态"};
    for (int i=0;i<7;++i) {
        f.root.Measure({48,320});f.root.Arrange({0,0,48,320});f.root.UpdateLayout();
        shown=state.render(scan.host,taskbar::measure(scan.host),value,0.1);
    }
    if (!shown || !state.vertical || !state.screens.front().animated() || state.screens.front().elements().size()!=2) return 181;
    if (state.screens.size()!=2 || Canvas::GetTop(trackOf(state.screens[1].element()))!=-100) return 203;
    state.clear();
    taskbar::TrayRegistry registry;
    taskbar::Mapping second{nullptr,{-1600,900,1600,60},-1600,900,1.25,false};
    registry.update(&f,layout::Box{-200,900,200,60});
    registry.update(&state,layout::Box{1700,900,220,60});
    std::vector<layout::Box> boxes;
    registry.project(second,boxes);
    if (boxes.size()!=1 || boxes[0].x!=1120 || boxes[0].width!=160) return 178;
    registry.update(&f,{});boxes.clear();registry.project(second,boxes);
    if (!boxes.empty()) return 179;
    // Identical clients without a unique mapping must not guess their order
    // or draw over either possible tray, including negative display origins.
    taskbar::Mapping first{nullptr,{0,900,1600,60},0,900,1.25,true};
    taskbar::Surface local;
    local.client={0,0,1280,48};
    taskbar::trays.update(&f,layout::Box{-200,900,200,60});
    taskbar::trays.update(&state,layout::Box{1450,900,150,60});
    taskbar::constrain(local,{first,second});
    taskbar::trays.update(&f,{});taskbar::trays.update(&state,{});
    auto plan=taskbar::subtract(local.client,local.native.boxes,false);
    return !local.map && plan.available==std::vector<taskbar::Interval>{{0,1120}}?0:195;
}
// No weather subtree, no Explorer HWND, no AutomationId. The same discovery,
// measurement and display path as the dispatcher must work from a cold start.
int testTaskbarLocal(bool dots) {
    Fixture f(false);
    f.root.Name(L"TaskbarFrame");
    Grid host,repeater,nested,toggle,app,tray;
    host.Name(L"RootGrid");
    tray.Name(L"SystemTrayFrameGrid");tray.Width(40);tray.HorizontalAlignment(HorizontalAlignment::Right);
    host.Children().Append(tray);
    f.root.Children().Append(host);
    f.layoutAt(320);
    auto early=taskbar::scan(f.root);
    if (early.host || early.trays.size()!=1) return 182;
    repeater.Name(L"TaskbarFrameRepeater");
    host.Children().Append(repeater);
    f.layoutAt(320);
    auto scan=taskbar::scan(f.root);
    if (scan.host!=host || taskbar::measure(host).native.ready()) return 183;
    nested.Name(L"RootGrid");
    toggle.Name(L"ExperienceToggleButton");
    repeater.Children().Append(nested);
    nested.Children().Append(toggle);
    Automation::AutomationProperties::SetAutomationId(f.start,L"");
    f.start.HorizontalAlignment(HorizontalAlignment::Left);f.start.Width(40);
    f.start.Margin({120,0,0,0});
    toggle.Children().Append(f.start);
    app.Name(L"TaskListButton");app.Width(40);app.HorizontalAlignment(HorizontalAlignment::Left);
    app.Margin({160,0,0,0});repeater.Children().Append(app);
    f.layoutAt(320);
    if (taskbar::scan(f.root).host!=host) return 184;
    auto initial=taskbar::measure(host);
    if (initial.map || initial.native.start!=f.start || initial.native.task!=app) return 185;
    taskbar::TaskbarState state;
    const auto value=dots?weather_ipc::Display{weather_ipc::Mode::mosaic,L"任务栏独立点阵滚动",L""}:
                          weather_ipc::Display{weather_ipc::Mode::normal,L"Normal scrolling without widgets across the entire desktop band",L"OK"};
    auto step=[&] {
        f.layoutAt(320);
        auto view=taskbar::measure(host);
        const bool shown=state.render(host,view,value,0.1);
        std::wcerr<<L"local display: "<<state.status<<L" samples="<<state.samples<<L" gaps:";
        for (auto gap:state.space.available) std::wcerr<<L" "<<gap.first<<L"-"<<gap.last;
        std::wcerr<<L"\n";
        if (!state.pending.empty() && state.samples==4 && !shown)
            dumpScreen(state.screens.front(),{state.layer.element(),state.pending.front().box()});
        return shown;
    };
    auto settle=[&] {
        for (int i=0;i<8;++i) step();
        return step();
    };
    if (!settle() || state.space.available!=std::vector<taskbar::Interval>{{0,120},{200,280}} ||
        !state.screens.front().animated() || state.screens.front().element().Opacity()!=1) {
        std::wcerr<<L"Local taskbar display: "<<state.status<<L" samples="<<state.samples<<L"\n";
        return 186;
    }
    if (state.screens.size()!=2 || !state.screens[1].animated() ||
        Canvas::GetLeft(trackOf(state.screens[1].element()))!=-120 ||
        state.screens[1].element().Opacity()!=1) return 202;
    auto canvas=state.layer.element();
    if (canvas.Opacity()!=1 || canvas.IsHitTestVisible() || state.screens.front().elements().size()!=(dots?1u:2u)) return 187;
    if (dots) {
        auto path=trackOf(state.screens.front().element()).Children().GetAt(0).as<Shapes::Path>();
        if (!path.Data().as<Media::GeometryGroup>().Children().Size()) return 188;
    } else if (std::wstring_view(rowText(state.screens.front(),0).Text())!=value.title ||
               rowText(state.screens.front(),1).Text()!=L"OK") return 189;
    // Left alignment, then Start temporarily disappears during a template rebuild.
    f.start.Margin({0,0,0,0});app.Margin({40,0,0,0});
    if (step() || canvas.Opacity()!=0) return 190;
    if (!settle() || state.screens.size()!=1) return 196;
    if (state.space.available!=std::vector<taskbar::Interval>{{80,280}}) return 197;
    for (auto const& peer:state.screens.front().elements()) {
        const auto b=watcher::bounds(peer,canvas);
        if (peer.Opacity()!=1 || std::abs(b.x-80)>0.5 || std::abs(b.width-200)>0.5) return 198;
    }
    // Repeat the alignment change in reverse without re-sending text.
    f.start.Margin({120,0,0,0});app.Margin({160,0,0,0});
    if (step() || canvas.Opacity()!=0 || !settle() || !state.screens.front().animated() ||
        state.space.available!=std::vector<taskbar::Interval>{{0,120},{200,280}}) return 199;
    toggle.Visibility(Visibility::Collapsed);
    if (!settle() || taskbar::measure(host).native.start || state.layer.element()!=canvas) return 191;
    app.Visibility(Visibility::Collapsed);
    if (step() || canvas.Opacity()!=0) return 192;
    app.Visibility(Visibility::Visible);toggle.Visibility(Visibility::Visible);
    if (!settle() || state.layer.element()!=canvas || host.Children().Size()!=3) return 193;
    state.clear();
    return host.Children().Size()==2 && repeater.Children().Size()==2?0:194;
}
// Two XAML Islands on one test dispatcher. Supply only the synthetic desktop
// origins; all local bounds, clipping, glyphs and animation are real XAML.
int testDesktopTrack() {
    using namespace taskbar;
    Fixture left(false),primary(false);
    TaskbarState a,b;
    for (Fixture* f:{&left,&primary}) {
        f->start.Width(200);
        f->root.Children().Append(f->start);
        f->layoutAt(320);
    }
    auto epoch=Band::Clock::now()-std::chrono::seconds(1);
    weather_ipc::Display value{weather_ipc::Mode::normal,std::wstring(15,L'W'),L"Info"};
    auto paint=[&](Fixture& f,TaskbarState& state,double x) {
        f.layoutAt(320);
        auto view=measure(f.root);
        view.map=Mapping{nullptr,{x,0,320,48},x,0,1,x==0};
        return state.render(f.root,view,value,0.1,epoch);
    };
    auto settle=[&] {
        // Primary arrives first, then an island physically to its left.
        for (int i=0;i<9;++i) {paint(primary,b,0);paint(left,a,-320);}
        return paint(primary,b,0) && paint(left,a,-320);
    };
    auto aligned=[&] {
        if (a.plan.length!=240 || b.plan.length!=240 || a.screens.size()!=1 || b.screens.size()!=1)
            return false;
        auto first=trackOf(a.screens.front().element()),next=trackOf(b.screens.front().element());
        return Canvas::GetLeft(first)==0 && Canvas::GetLeft(next)==-120 &&
            first.Children().GetAt(1).Opacity()==0 && next.Children().GetAt(1).Opacity()==0 &&
            first.ActualWidth()>120 && first.ActualWidth()<=240;
    };
    if (!settle() || !aligned()) return 204;
    value={weather_ipc::Mode::mosaic,L"跨屏点阵",L""};
    if (!settle() || !aligned() || b.plan.local[0].column!=40) return 205;
    value.title=L"跨屏点阵全局滚动动画";
    if (!settle()) return 206;
    for (auto* state:{&a,&b}) {
        auto track=trackOf(state->screens.front().element());
        if (track.Children().GetAt(1).Opacity()!=1) return 207;
    }
    a.clear();
    if (!paint(primary,b,0) || b.plan.length!=120 ||
        Canvas::GetLeft(trackOf(b.screens.front().element()))!=0) return 208;
    if (!settle() || b.plan.length!=240 || Canvas::GetLeft(trackOf(b.screens.front().element()))!=-120)
        return 209;
    a.clear();b.clear();
    return left.root.Children().Size()==1 && primary.root.Children().Size()==1?0:210;
}
int testMixedTrack() {
    using namespace taskbar;
    Fixture f(false);
    f.start.Width(160);f.root.Children().Append(f.start);
    TaskbarState state;
    int other=0;
    band.publish(&other,{-1280,0},{{0,0,88,48,1.5,true}});
    auto epoch=Band::Clock::now();
    auto settle=[&](weather_ipc::Display value) {
        bool ready=false;
        for (int i=0;i<10;++i) {
            f.layoutAt(320);
            ready=state.render(f.root,measure(f.root),value,0.1,epoch);
        }
        return ready;
    };
    weather_ipc::Display normalText{weather_ipc::Mode::normal,L"A中🌈",L"内容"};
    if (!settle(normalText) || !state.plan.mixedAxes) return 211;
    auto track=trackOf(state.screens.front().element());
    auto cells=track.Children().GetAt(0).as<StackPanel>();
    if (Canvas::GetLeft(track)!=-88 || cells.Children().Size()!=3 ||
        cells.Children().GetAt(2).as<TextBlock>().Text()!=L"🌈") return 212;
    auto text=L"A中9";
    if (mosaic::encodeAlpha(text,13,false,true).size()!=42 ||
        mosaic::encodeAlpha(text,21,true,true).size()!=66) return 213;
    if (!settle({weather_ipc::Mode::mosaic,text,L""})) return 214;
    track=trackOf(state.screens.front().element());
    if (Canvas::GetLeft(track)!=-84 || track.Children().GetAt(1).Opacity()!=0) return 215;
    auto raster=mosaic::rasterFor(text,13,false,true);
    if (raster!=mosaic::rasterFor(text,13,false,true) || raster==mosaic::rasterFor(text,21,true,true)) return 217;
    band.remove(&other);
    if (!settle(normalText) || state.plan.mixedAxes || rowText(state.screens.front(),0).Text()!=L"A中🌈") return 216;
    Grid clock;
    clock.Name(L"DateTimeIcon");clock.Width(40);clock.HorizontalAlignment(HorizontalAlignment::Left);
    f.root.Children().Append(clock);
    if (!settle(normalText) || state.plan.length!=120 || state.plan.local.front().area.along!=40) return 218;
    state.clear();
    return 0;
}
int testDiscovery() {
    Fixture f;
    // A root was observed before the weather template existed.
    f.button.Children().Clear();
    f.layoutAt(320);
    auto empty=discovery::scan(f.root);
    if (!empty.targets.empty() || !empty.visited) return 81;
    discovery::Retry retry;
    auto now=discovery::Retry::Clock::now();
    if (!retry.due(now)) return 82;
    retry.scanned(now,false);
    if (retry.due(now) || !retry.due(now+std::chrono::seconds(1))) return 83;
    f.button.Children().Append(f.panel);
    f.layoutAt(320);
    auto late=discovery::scan(f.root);
    if (late.targets.size()!=1 || late.targets[0]!=f.button || late.named<2) {
        std::wcerr<<L"late scan visited="<<late.visited<<L" named="<<late.named<<L" targets="<<late.targets.size()
            <<L" button children="<<f.button.Children().Size()<<L" panel children="<<f.panel.Children().Size()
            <<L" panel name="<<f.panel.Name().c_str()<<L" grid name="<<f.weather.Name().c_str()<<L"\n";
        return 84;
    }
    // Desktop XAML can expose Children before either Parent API is populated.
    // Direct candidate resolution is opportunistic; the root scan above MUST
    // find the exact button even when both direct lookups return null.
    auto fromGrid=discovery::target(f.weather),fromPanel=discovery::target(f.panel);
    if ((fromGrid && fromGrid!=f.button) || (fromPanel && fromPanel!=f.button) ||
        discovery::parts(f.button).grid!=f.weather) return 85;
    retry.scanned(now+std::chrono::seconds(1),true);
    if (retry.due(now+std::chrono::hours(1))) return 86;
    f.weather.Name(L"UnrelatedGrid");
    if (!discovery::scan(f.root).targets.empty()) return 87;
    f.weather.Name(L"AugmentedEntryPointContentGrid");
    retry.reset();
    for (unsigned i=0;i<discovery::Retry::delays.size();++i) {
        now+=std::chrono::seconds(30);
        if (!retry.due(now)) return 88;
        retry.scanned(now,false);
    }
    if (retry.due(now+std::chrono::hours(1)) || !discovery::scan(f.root,1).truncated) return 89;
    return 0;
}
int testRaster() {
    auto sample=mosaic::geometry({1,0,512},10,2,false);
    if (sample.Children().Size()!=2) return 146;
    auto last=sample.Children().GetAt(1).as<Media::RectangleGeometry>().Rect();
    if (last.X!=3 || last.Y!=13.5 || last.Width!=1 || last.Height!=last.Width) return 147;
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
int testPeerFallback() {
    Fixture f;
    f.start.Visibility(Visibility::Collapsed);
    f.button.Width(216);
    f.weather.HorizontalAlignment(HorizontalAlignment::Left);
    f.layoutAt(320);
    watcher::GapSensor sensor;
    display::Screen screen;
    auto region=sensor.sample(f.weather,f.button,f.root,f.panel);
    if (!region || region->host!=f.panel || std::abs(region->area.width-74)>1) return 50;
    auto before=watcher::bounds(f.weather,f.panel);
    weather_ipc::Display value{weather_ipc::Mode::normal,L"Title",L"Message"};
    screen.draw(*region,f.weather,value,0);
    f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0) || screen.element().Opacity()!=1) { dumpScreen(screen,*region); return 51; }
    auto placed=watcher::bounds(screen.element(),f.panel);
    if (std::abs(placed.x-region->area.x)>0.5 || placed.x<before.x+before.width) return 52;
    value={weather_ipc::Mode::mosaic,L"你好 Windows",L""};
    screen.draw(*region,f.weather,value,0); f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0) || !screen.element().try_as<Canvas>()) return 53;
    f.button.Height(40); f.layoutAt(320);
    region=sensor.sample(f.weather,f.button,f.root,f.panel);
    if (!region) return 54;
    screen.draw(*region,f.weather,value,0);
    f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0)) return 55;
    screen.remove();
    f.layoutAt(320);
    if (f.panel.Children().Size()!=1 || f.weather.Children().Size()!=1) return 56;
    f.button.Width(136); f.layoutAt(320);
    if (sensor.sample(f.weather,f.button,f.root,f.panel)) return 57;
    return 0;
}
int testNativeRich() {
    Fixture f;
    f.start.Visibility(Visibility::Collapsed);
    f.button.Width(216); f.panel.Width(152); f.panel.MaxWidth(152);
    f.weather.Margin({10,0,0,0});
    f.layoutAt(320);
    watcher::GapSensor sensor;
    display::Screen screen;
    native_peer::Attachment baseline;
    if (!baseline.install(f.panel,f.weather)) return 90;
    f.layoutAt(320);
    if (native_peer::position(baseline.text(),f.panel,f.weather,f.button)!=native_peer::Placement::visible) return 91;
    const auto baselineX=watcher::bounds(baseline.text(),f.panel).x;
    baseline.remove();
    auto region=sensor.sample(f.weather,f.button,f.root,f.panel);
    if (!region || std::abs(region->area.width-64)>1 || std::abs(region->area.x-baselineX)>0.5) return 92;
    weather_ipc::Display value{weather_ipc::Mode::normal,L"CPU",L"25%"};
    screen.draw(*region,f.weather,value,0); f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0) || f.panel.Children().Size()!=3) { dumpScreen(screen,*region); return 93; }
    auto title=rowText(screen,0),message=rowText(screen,1);
    auto a=watcher::bounds(title,f.panel),b=watcher::bounds(message,f.panel);
    if (screen.elements()[0].Opacity()!=1 || screen.elements()[1].Opacity()!=1 || !layout::fits(a,region->area) ||
        !layout::fits(b,region->area) || a.y+a.height>b.y+0.5 ||
        title.FontSize()!=f.title.FontSize() || message.FontSize()!=f.message.FontSize()) return 94;
    // Each single line centers vertically while retaining its own sampled style.
    const auto centered=[&](TextBlock const& row) {
        const auto p=watcher::bounds(row,f.panel);
        return std::abs(p.y+p.height/2-(region->area.y+region->area.height/2))<=0.5 &&
            std::abs(p.x-region->area.x)<=0.5;
    };
    value.message=L"";
    screen.draw(*region,f.weather,value,0); f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0) || screen.elements().size()!=2 ||
        screen.elements()[0].Opacity()!=1 || screen.elements()[1].Opacity()!=0 ||
        !centered(title) || title.Foreground()!=f.title.Foreground() ||
        title.FontSize()!=f.title.FontSize() || rowText(screen,0,1).Opacity()!=0 ||
        rowText(screen,1,1).Opacity()!=0) return 102;
    value.title=L""; value.message=L"25%";
    screen.draw(*region,f.weather,value,0); f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0) || screen.elements()[0].Opacity()!=0 || screen.elements()[1].Opacity()!=1 ||
        !centered(message) || message.Foreground()!=f.message.Foreground() ||
        message.FontSize()!=f.message.FontSize() || rowText(screen,0,1).Opacity()!=0 ||
        rowText(screen,1,1).Opacity()!=0) return 103;
    // Single-line marquee uses the same centered vertical band.
    value.message=std::wstring(80,L'W');
    screen.draw(*region,f.weather,value,0); f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0.1) || screen.elements()[0].Opacity()!=0 || screen.elements()[1].Opacity()!=1) return 104;
    auto moving=watcher::bounds(message,f.panel);
    if (std::abs(moving.y+moving.height/2-(region->area.y+region->area.height/2))>0.5 ||
        !screen.animated() || rowText(screen,1,1).Opacity()!=1) return 105;
    value.message=L"25%";
    value.title=std::wstring(80,L'W');
    screen.draw(*region,f.weather,value,0); f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0.1)) { dumpScreen(screen,*region); return 95; }
    auto clip=screen.element().Clip().as<Media::RectangleGeometry>().Rect();
    if (!screen.animated() || clip.Width<=0 || clip.Width>region->area.width+0.5 || screen.elements()[1].Opacity()!=1) return 96;
    value={weather_ipc::Mode::mosaic,L"你好 Windows",L""};
    screen.draw(*region,f.weather,value,0); f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0) || f.panel.Children().Size()!=2) return 97;
    auto image=screen.element().try_as<Canvas>();
    if (!image || image.Opacity()!=1 || !layout::fits(watcher::bounds(image,f.panel),region->area) ||
        std::abs(watcher::bounds(image,f.panel).x-region->area.x)>0.5) return 98;
    // Clear every mode without leaving invisible native peers or a marker.
    for (auto blank:{weather_ipc::Display{},weather_ipc::Display{weather_ipc::Mode::normal,L"",L""},
                     weather_ipc::Display{weather_ipc::Mode::mosaic,L"",L""}}) {
        if (screen.draw(*region,f.weather,blank,0) || !screen.elements().empty() ||
            f.panel.Children().Size()!=1 || native_peer::hasMarker(f.panel)) return 106;
        screen.draw(*region,f.weather,value,0); f.layoutAt(320);
        if (!screen.draw(*region,f.weather,value,0)) return 107;
    }
    screen.remove();
    if (f.panel.Children().Size()!=1 || f.panel.Width()!=152 || f.panel.MaxWidth()!=152 ||
        f.button.Width()!=216 || f.weather.Width()!=136) return 99;
    if (!baseline.install(f.panel,f.weather)) return 100;
    f.layoutAt(320);
    if (native_peer::position(baseline.text(),f.panel,f.weather,f.button)!=native_peer::Placement::visible) return 101;
    baseline.remove(); return 0;
}
int testGapOverlay() {
    Fixture f;
    // Reproduce the real constraint: RootPanel and outer Button remain
    // narrow and explicitly clipped. StartButton is much farther right.
    f.root.Name(L"RootGrid");
    f.button.Height(40); // The 48px host, not the 40px button, determines dot count.
    f.button.Width(216);f.panel.Width(152);f.panel.MaxWidth(152);
    f.weather.Margin({10,0,0,0});
    Media::RectangleGeometry clip;clip.Rect({0,0,216,48});f.button.Clip(clip);
    f.layoutAt(320);
    watcher::GapSensor sensor;
    watcher::GapOverlay overlay;
    display::Screen screen;
    auto now=layout::GapClock::now();
    auto step=[&] {
        sensor.observe(f.weather,f.button,f.root,f.panel);
        auto region=overlay.sample(sensor,f.weather,f.button,f.panel,now);
        now+=std::chrono::milliseconds(250);
        return region;
    };
    for (int i=0;i<3;++i) if (step() || overlay.element()) return 110;
    step();f.layoutAt(320);
    auto region=step();
    if (!region || !region->sharedOverlay || region->host!=overlay.element() ||
        std::abs(region->area.x-216)>0.5 || std::abs(region->area.width-56)>0.5 ||
        std::abs(sensor.measuredGap()-56)>0.5) {
        std::wcerr<<L"Overlay "<<overlay.status()<<L" samples="<<overlay.samples()
            <<L" area="<<(region?region->area.width:-1)<<L" x="<<(region?region->area.x:-1)<<L"\n";
        return 111;
    }
    if (f.panel.Width()!=152 || f.panel.ActualWidth()!=152 || f.button.Width()!=216 ||
        f.button.Clip()!=clip || overlay.element().IsHitTestVisible() ||
        f.root.Children().Size()!=3 || f.panel.Children().Size()!=1) return 112;
    weather_ipc::Display value{weather_ipc::Mode::normal,L"CPU 25% Memory 8.2GB",L"正常"};
    screen.draw(*region,f.weather,value,0);f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0)) {dumpScreen(screen,*region);return 113;}
    auto title=rowText(screen,0);
    auto t=watcher::bounds(title,region->host);
    auto visible=layout::intersect(t,region->area);
    if (!visible || std::abs(visible->x-216)>0.5 || visible->x+visible->width>272.5 || title.IsHitTestVisible()) return 114;
    value={weather_ipc::Mode::mosaic,L"你好 Windows 123456789",L""};
    screen.draw(*region,f.weather,value,0);f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0)) {dumpScreen(screen,*region);return 115;}
    auto image=screen.element().as<Canvas>();
    auto ib=watcher::bounds(image,region->host);
    if (std::abs(ib.y-5)>0.5 || std::abs(ib.height-38)>0.5 || std::abs(ib.x-216)>0.5 || ib.x+ib.width>272.5 || image.Opacity()!=1) return 116;
    // A moving StartButton invalidates the overlay immediately.
    f.start.Width(80);f.layoutAt(320);
    if (step() || overlay.element() || f.root.Children().Size()!=2) return 117;
    // No rich peer may fall back inside the weather button while unstable.
    if (overlay.element()) return 118;
    screen.hide();
    if (screen.animated() || image.Opacity()!=0) return 119;
    for (int i=0;i<3;++i) step();
    f.layoutAt(320);region=step();
    if (!region || std::abs(region->area.x-216)>0.5 || std::abs(region->area.width-24)>0.5) return 120;
    screen.draw(*region,f.weather,value,0);f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0)) return 121;
    // Resize only the outer button, leaving the ContentGrid unchanged.
    f.button.Width(220);f.layoutAt(320);
    if (step() || overlay.element() || std::abs(sensor.measuredGap()-20)>0.5) return 127;
    for (int i=0;i<3;++i) step();f.layoutAt(320);region=step();
    if (!region || std::abs(region->area.x-220)>0.5 || std::abs(region->area.width-20)>0.5) return 128;
    f.button.Width(216);f.start.Visibility(Visibility::Collapsed);f.layoutAt(320);
    if (step() || overlay.element()) return 122;
    screen.remove();overlay.reset();overlay.reset();f.layoutAt(320);
    if (f.root.Children().Size()!=2 || f.panel.Children().Size()!=1 || f.panel.Width()!=152 ||
        f.button.Width()!=216 || f.weather.Width()!=136) return 123;
    // An overlapping or touching StartButton never creates a Canvas.
    f.start.Visibility(Visibility::Visible);f.start.Width(104);f.layoutAt(320);sensor.rediscover();
    for (int i=0;i<8;++i) if (step() || overlay.element() || f.root.Children().Size()!=2) return 126;
    overlay.reset();f.start.Width(80);f.layoutAt(320);
    // Do not take over another owner's overlay.
    f.start.Visibility(Visibility::Visible);f.layoutAt(320);sensor.rediscover();
    Canvas foreign;foreign.Name(watcher::gapOverlayName);f.root.Children().Append(foreign);
    f.layoutAt(320);
    for (int i=0;i<5;++i) if (step()) return 124;
    overlay.reset();
    if (f.root.Children().Size()!=3 || f.root.Children().GetAt(2)!=foreign) return 125;
    return 0;
}
int testVertical() {
    Fixture f;
    f.root.Width(48); f.root.Height(320);
    auto arrange=[&] {
        f.root.Measure({48,320}); f.root.Arrange({0,0,48,320}); f.root.UpdateLayout();
    };
    for (auto const& item:{f.button,f.panel,f.weather,f.start}) {
        item.Width(48); item.Height(48);
        item.HorizontalAlignment(HorizontalAlignment::Left);
        item.VerticalAlignment(VerticalAlignment::Top);
    }
    f.start.Margin({0,176,0,0});
    arrange();
    watcher::GapSensor sensor;watcher::GapOverlay overlay;display::Screen screen;
    auto now=layout::GapClock::now();
    auto step=[&] {
        sensor.observe(f.weather,f.button,f.root,f.panel);
        auto r=overlay.sample(sensor,f.weather,f.button,f.panel,now);
        now+=std::chrono::milliseconds(250);
        return r;
    };
    for (int i=0;i<4;++i) step();
    arrange();auto region=step();
    if (!region || !region->vertical || region->area.y!=48 || region->area.height!=128) return 152;
    weather_ipc::Display value{weather_ipc::Mode::normal,L"ABCDEFGHIJKLMNOPQRSTUVWXYZ",L"深圳"};
    screen.draw(*region,f.weather,value,0);arrange();
    if (!screen.draw(*region,f.weather,value,0.1) || !screen.animated() ||
        rowText(screen,0).Text().size()!=51 || Canvas::GetTop(rowText(screen,0,1))<=128 ||
        Canvas::GetLeft(rowText(screen,0,1))!=0) return 153;
    auto a=watcher::bounds(screen.element(),region->host);
    auto b=watcher::bounds(screen.elements()[1],region->host);
    if (a.x+a.width>b.x+0.5 || !layout::fits(a,region->area) || !layout::fits(b,region->area)) return 154;
    value={weather_ipc::Mode::mosaic,L"深圳天气晴朗",L""};
    screen.draw(*region,f.weather,value,0);arrange();
    if (!screen.draw(*region,f.weather,value,0.1) || !screen.animated()) return 155;
    auto copy=trackOf(screen.element()).Children().GetAt(1).as<Shapes::Path>();
    auto box=watcher::bounds(screen.element(),region->host);
    if (box.width!=38 || box.x!=5 || box.y!=48 || Canvas::GetTop(copy)!=copy.Height() ||
        Canvas::GetLeft(copy)!=0 || copy.Width()!=38) return 156;
    screen.remove();
    // Reverse the order: the bottommost task icon now sets the upper boundary.
    f.start.Margin({0,0,0,0}); f.button.Margin({0,272,0,0});
    Grid app;app.Name(L"TaskListButton");app.Height(40);app.Width(48);
    app.VerticalAlignment(VerticalAlignment::Top);app.Margin({0,48,0,0});
    f.root.Children().Append(app);arrange();
    if (step() || overlay.element()) return 157;
    for (int i=0;i<3;++i) step();
    arrange();region=step();
    if (!region || !region->vertical || region->area.y!=88 || region->area.height!=184 ||
        sensor.edgeElement()!=app) return 158;
    app.Height(230);arrange();
    if (step() || overlay.element()) return 159;
    return 0;
}
int testLeftTaskGap() {
    Fixture f;
    // Nested app list, full-width layout placeholder and nested tray:
    // none of these containers may be mistaken for the last app.
    Grid repeater;repeater.Name(L"TaskbarFrameRepeater");
    Grid narrow;narrow.Name(L"NarrowCommonGrid");
    Media::RectangleGeometry clip;clip.Rect({150,0,250,48});narrow.Clip(clip);
    f.root.Children().Clear();f.root.Children().Append(narrow);narrow.Children().Append(repeater);
    f.start.HorizontalAlignment(HorizontalAlignment::Left);
    repeater.Children().Append(f.start);
    Grid app1,app2,tray,appList,placeholder,inner,trap;
    app1.Name(L"TaskListButton");app2.Name(L"TaskListLabeledButton");
    placeholder.Name(L"FullWidthPlaceholder");
    repeater.Children().Append(placeholder);repeater.Children().Append(appList);
    appList.Children().Append(inner);
    tray.Name(L"SystemTrayFrame");
    for (auto const& app:{app1,app2}) {
        app.Width(40);app.Height(40);app.HorizontalAlignment(HorizontalAlignment::Left);
        inner.Children().Append(app);
    }
    app1.Margin({48,0,0,0});app2.Margin({88,0,0,0});
    // Outer button includes 80 DIP of transparent leading padding.
    f.button.Width(216);f.button.HorizontalAlignment(HorizontalAlignment::Left);
    f.panel.Width(152);f.panel.HorizontalAlignment(HorizontalAlignment::Right);
    f.weather.HorizontalAlignment(HorizontalAlignment::Right);
    Border background;background.Name(L"BackgroundElement");background.Width(136);background.Height(40);
    background.HorizontalAlignment(HorizontalAlignment::Right);f.panel.Children().InsertAt(0,background);
    f.button.Margin({160,0,0,0});repeater.Children().Append(f.button);
    tray.Width(24);tray.Height(40);tray.HorizontalAlignment(HorizontalAlignment::Right);
    trap.Name(L"TaskListButton");trap.Width(24);trap.Height(40);tray.Children().Append(trap);
    repeater.Children().Append(tray);
    f.layoutAt(400);
    watcher::GapSensor sensor;watcher::GapOverlay overlay;display::Screen screen;
    auto now=layout::GapClock::now();
    auto step=[&] {
        sensor.observe(f.weather,f.button,f.root,f.panel);
        auto region=overlay.sample(sensor,f.weather,f.button,f.panel,now);
        now+=std::chrono::milliseconds(250);return region;
    };
    for (int i=0;i<3;++i) if (step() || overlay.element()) return 130;
    step();f.layoutAt(400);auto region=step();
    if (!region || sensor.gapSide()!=layout::GapSide::leftOfWeather ||
        sensor.edgeElement()!=app2 || std::abs(sensor.measuredGap()-112)>0.5 ||
        std::abs(region->area.x-128)>0.5 || std::abs(region->area.width-112)>0.5 || std::abs(region->area.x+region->area.width-240)>0.5) {
        std::wcerr<<L"Left gap "<<overlay.status()<<L" gap="<<sensor.measuredGap()
            <<L" edge="<<(sensor.edgeElement()?sensor.edgeElement().Name().c_str():L"none")
            <<L" x="<<(region?region->area.x:-1)<<L" width="<<(region?region->area.width:-1)<<L"\n";
        return 131;
    }
    if (watcher::leftWeatherEdge(f.weather,f.panel)!=background ||
        watcher::leftGapHost(f.button,app2,f.root,f.weather,f.panel)!=f.root ||
        f.root.Children().Size()!=2 || narrow.Clip()!=clip) return 132;
    weather_ipc::Display value{weather_ipc::Mode::normal,L"CPU 25% Memory 8.2GB",L"正常"};
    screen.draw(*region,f.weather,value,0);f.layoutAt(400);
    if (!screen.draw(*region,f.weather,value,0)) {dumpScreen(screen,*region);return 133;}
    auto t=watcher::bounds(screen.element(),region->host);
    if (std::abs(t.x-128)>0.5) return 134;
    value={weather_ipc::Mode::mosaic,L"你好 Windows 123456789",L""};
    screen.draw(*region,f.weather,value,0);f.layoutAt(400);
    if (!screen.draw(*region,f.weather,value,0)) return 135;
    auto image=watcher::bounds(screen.element(),region->host);
    if (!layout::fits(image,region->area) || image.x+image.width>240.5) return 136;
    // Newly added icon immediately invalidates the current gap.
    Grid app3;app3.Name(L"TaskListLabeledButton");app3.Width(40);app3.Height(40);
    app3.HorizontalAlignment(HorizontalAlignment::Left);app3.Margin({128,0,0,0});
    inner.Children().Append(app3);f.layoutAt(400);
    if (step() || overlay.element() || sensor.edgeElement()!=app3) return 137;
    for (int i=0;i<3;++i) step();f.layoutAt(400);region=step();
    if (!region || std::abs(region->area.x-168)>0.5 || std::abs(region->area.width-72)>0.5) return 138;
    app3.Visibility(Visibility::Collapsed);f.layoutAt(400);
    if (step() || overlay.element() || sensor.edgeElement()!=app2) return 139;
    // Overlap must hide, not select an earlier icon or use the tray side.
    app2.Width(160);f.layoutAt(400);
    if (step() || sensor.measurement() || overlay.element()) return 140;
    app2.Width(40);app1.Visibility(Visibility::Collapsed);app2.Visibility(Visibility::Collapsed);f.layoutAt(400);
    if (step() || sensor.measurement() || sensor.edgeElement()) return 144;
    // Switch back to center alignment without restarting the watcher.
    f.button.Margin({0,0,0,0});f.button.Width(216);
    narrow.Clip(nullptr);
    f.panel.Children().RemoveAt(0);f.panel.Width(136);
    f.weather.HorizontalAlignment(HorizontalAlignment::Left);
    f.panel.HorizontalAlignment(HorizontalAlignment::Left);
    f.start.HorizontalAlignment(HorizontalAlignment::Right);
    app1.Visibility(Visibility::Collapsed);app2.Visibility(Visibility::Collapsed);
    f.layoutAt(400);
    if (step() || sensor.gapSide()!=layout::GapSide::rightOfWeather || sensor.edgeElement()!=f.start) return 141;
    for (int i=0;i<3;++i) step();f.layoutAt(400);region=step();
    if (!region || std::abs(region->area.x-216)>0.5 || std::abs(region->area.width-136)>0.5) return 142;
    screen.remove();overlay.reset();
    if (f.button.Width()!=216 || f.panel.Width()!=136 || f.root.Children().Size()!=1 ||
        repeater.Children().Size()!=5 || inner.Children().Size()!=3 || tray.Width()!=24) return 143;
    return 0;
}
int testReadOnlyWatcher() {
    Fixture f;
    watcher::GapSensor sensor;
    f.panel.MaxWidth(136);f.button.Width(216);f.layoutAt(320);
    sensor.observe(f.weather,f.button,f.root,f.panel);
    if (f.panel.Width()!=136 || sensor.measuredGap()!=56 || sensor.requestedWidth()!=272) return 63;
    f.panel.ClearValue(FrameworkElement::WidthProperty());
    f.layoutAt(320);
    sensor.observe(f.weather,f.button,f.root,f.panel);
    if (f.panel.ReadLocalValue(FrameworkElement::WidthProperty())!=DependencyProperty::UnsetValue()) return 64;
    f.panel.Width(120);
    sensor.reset();
    if (f.panel.Width()!=120) return 65;
    return 0;
}
int testNativeBaseline() {
    Fixture f;
    f.start.Visibility(Visibility::Collapsed);
    f.button.Width(216);
    f.panel.MaxWidth(136);
    f.layoutAt(320);
    watcher::GapSensor sensor;
    native_peer::Attachment peer;
    if (!peer.install(f.panel,f.weather) || !peer.text() || peer.text().Text()!=Greeting) return 70;
    f.layoutAt(320);
    if (native_peer::position(peer.text(),f.panel,f.weather,f.button)!=native_peer::Placement::visible ||
        peer.text().Opacity()!=1 || f.panel.Children().Size()!=2 || peer.text().IsHitTestVisible()) return 71;
    auto actual=native_peer::bounds(peer.text(),f.panel);
    if (actual.x<136 || actual.x+actual.width>216.5 || f.panel.ActualWidth()!=136) return 72;
    sensor.observe(f.weather,f.button,f.root,f.panel);
    if (sensor.measuredGap()!=0 || f.panel.Width()!=136 || peer.text().Opacity()!=1) return 73;
    peer.update(L"CPU 25%");
    f.layoutAt(320);
    if (native_peer::position(peer.text(),f.panel,f.weather,f.button)!=native_peer::Placement::visible ||
        peer.text().Text()!=L"CPU 25%") return 74;
    f.button.Width(136); f.layoutAt(320);
    if (native_peer::position(peer.text(),f.panel,f.weather,f.button)!=native_peer::Placement::noSpace ||
        peer.text().Opacity()!=0) return 75;
    f.button.Width(216); f.layoutAt(320);
    if (native_peer::position(peer.text(),f.panel,f.weather,f.button)!=native_peer::Placement::visible) return 76;
    f.panel.Children().RemoveAt(1);
    if (peer.intact(f.panel,f.weather) || !peer.install(f.panel,f.weather)) return 77;
    peer.remove(); peer.remove();
    if (f.panel.Children().Size()!=1 || f.panel.Width()!=136) return 78;
    TextBlock foreign; foreign.Name(Marker); f.panel.Children().Append(foreign);
    if (peer.install(f.panel,f.weather)) return 79;
    peer.remove();
    if (f.panel.Children().Size()!=2 || f.panel.Children().GetAt(1)!=foreign) return 80;
    return 0;
}
int exercise(std::string_view scenario) {
    Fixture f;
    watcher::GapSensor sensor;
    display::Screen screen;
    auto region=sensor.sample(f.weather,f.button,f.root,f.panel);
    sensor.observe(f.weather,f.button,f.root,f.panel);
    if (f.panel.Width()!=136 || sensor.measurement() || sensor.measuredGap()!=0) return 60;
    f.layoutAt(320);
    region=sensor.sample(f.weather,f.button,f.root,f.panel);
    if (!region || region->host!=f.panel || std::abs(region->area.width-130)>1) {
        auto w=watcher::bounds(f.weather,f.root),s=watcher::bounds(f.start,f.root),b=watcher::bounds(f.button,f.root);
        std::wcerr<<L"Gap status="<<sensor.status()<<L" root="<<f.root.ActualWidth()<<L"x"<<f.root.ActualHeight()
            <<L" weather="<<w.x<<L","<<w.y<<L","<<w.width<<L","<<w.height
            <<L" start="<<s.x<<L","<<s.y<<L","<<s.width<<L","<<s.height
            <<L" button="<<b.x<<L","<<b.y<<L","<<b.width<<L","<<b.height
            <<L" root type="<<winrt::get_class_name(watcher::rootOf(f.weather)).c_str()
            <<L" rootIsFixture="<<(watcher::rootOf(f.weather)==f.root)
            <<L" startName="<<f.start.Name().c_str()<<L" visible="<<watcher::visible(f.start)
            <<L" rootVisualChildren="<<Media::VisualTreeHelper::GetChildrenCount(f.root)
            <<L" region="<<(region?region->area.width:-1)<<L"\n";
        for (DependencyObject n=f.weather;n;n=watcher::parent(n)) {
            auto e=n.try_as<FrameworkElement>();
            std::wcerr<<L"Ancestor "<<winrt::get_class_name(n).c_str()<<L" "<<(e?e.Name().c_str():L"")
                <<L" isFixture="<<(n==f.root)<<L" children="<<Media::VisualTreeHelper::GetChildrenCount(n)<<L"\n";
        }
        FrameworkElement direct{nullptr}; double distance=1e100; unsigned budget=4096;
        watcher::findStart(f.root,f.root,w,direct,distance,budget);
        std::wcerr<<L"Direct fixture search="<<static_cast<bool>(direct)<<L"\n";
        return 10;
    }
    auto before=watcher::bounds(f.weather,f.root);
    weather_ipc::Display value{weather_ipc::Mode::normal,L"Title",L"Message"};
    screen.draw(*region,f.weather,value,0);
    f.layoutAt(320);
    if (!screen.draw(*region,f.weather,value,0) || !screen.element() ||
        screen.element().IsHitTestVisible() || f.panel.Children().Size()!=3) { dumpScreen(screen,*region); return 11; }
    auto overlay=screen.element();
    if (screen.elements().size()!=2) return 12;
    for (auto const& e:screen.elements()) {
        uint32_t index{};
        if (!e.try_as<Canvas>() || trackOf(e).Children().Size()!=2 || !f.panel.Children().IndexOf(e,index) || !e.Clip() || e.IsHitTestVisible()) return 12;
    }
    auto title=rowText(screen,0);
    auto message=rowText(screen,1);
    if (screen.animated() || title.Text()!=L"Title" || message.Text()!=L"Message" ||
        title.FontSize()!=f.title.FontSize() || message.FontSize()!=f.message.FontSize() ||
        title.Foreground()!=f.title.Foreground() || message.Foreground()!=f.message.Foreground()) return 13;
    if (scenario=="rebuild") {
        f.panel.Children().RemoveAt(1);
        screen.draw(*region,f.weather,value,0);
        f.layoutAt(320);
        if (!screen.draw(*region,f.weather,value,0) || screen.element()==overlay || f.panel.Children().Size()!=3) return 14;
        overlay=screen.element();
        for (int i=0;i<20;++i) if (!screen.draw(*region,f.weather,value,0.05) ||
            screen.element()!=overlay || f.panel.Children().Size()!=3) return 15;
    } else if (scenario=="window") {
        value.title=std::wstring(100,L'W');
        screen.draw(*region,f.weather,value,0); f.layoutAt(320);
        if (!screen.draw(*region,f.weather,value,0.1)) { dumpScreen(screen,*region); return 16; }
        auto moved=watcher::bounds(screen.element(),f.panel);
        auto clipped=screen.element().Clip().as<Media::RectangleGeometry>().Rect();
        if (std::abs(moved.x-region->area.x)>0.5 || !screen.animated() || clipped.Width<=0 || clipped.Width>region->area.width+0.5 ||
            screen.elements()[1].Opacity()!=1 || std::abs(watcher::bounds(message,f.panel).x-region->area.x)>0.5) return 16;
        value={weather_ipc::Mode::mosaic,L"HELLO WORLD 123456789",L""};
        screen.draw(*region,f.weather,value,0); f.layoutAt(320);
        if (!screen.draw(*region,f.weather,value,0)) return 17;
        if (screen.elements().size()!=1 || f.panel.Children().Size()!=2) return 18;
        auto image=screen.element().as<Canvas>();
        if (image.Height()!=38 || image.Width()<=0 || trackOf(image).Children().Size()!=2) return 19;
        auto front=trackOf(image).Children().GetAt(0).as<Shapes::Path>();
        auto copy=trackOf(image).Children().GetAt(1).as<Shapes::Path>();
        auto dots=front.Data().as<Media::GeometryGroup>();
        if (!dots.Children().Size() || copy.Data()==front.Data() || copy.Data().as<Media::GeometryGroup>().Children().Size()!=dots.Children().Size() || !front.Fill() ||
            front.IsHitTestVisible() || copy.IsHitTestVisible()) return 20;
        auto rect=dots.Children().GetAt(0).as<Media::RectangleGeometry>().Rect();
        if (std::abs(rect.Width-2)>0.01 || rect.Height!=rect.Width) return 145;
        if (!screen.draw(*region,f.weather,value,0.1) || front.Data()!=dots ||
            !screen.animated() || std::abs(Canvas::GetLeft(copy)-front.Width())>0.01) return 21;
        f.button.Width(136); f.layoutAt(184);
        if (sensor.sample(f.weather,f.button,f.root,f.panel)) return 22;
        if (f.panel.Width()!=136) return 61;
        screen.hide();
        if (screen.animated() || image.Opacity()!=0) return 23;
        f.button.Width(272); f.layoutAt(320);
        sensor.sample(f.weather,f.button,f.root,f.panel);
        f.layoutAt(320);
        region=sensor.sample(f.weather,f.button,f.root,f.panel);
        if (!region || !screen.draw(*region,f.weather,value,0) || !screen.animated()) return 24;
        uint32_t index{};
        if (!f.root.Children().IndexOf(f.start,index)) return 28;
        f.root.Children().RemoveAt(index);
        Grid replacement;
        replacement.Name(L"LaunchListButton"); Automation::AutomationProperties::SetAutomationId(replacement,L"StartButton"); replacement.Width(64); replacement.Height(40);
        replacement.HorizontalAlignment(HorizontalAlignment::Right);
        f.root.Children().Append(replacement);
        f.layoutAt(320);
        sensor.rediscover();
        sensor.sample(f.weather,f.button,f.root,f.panel);
        f.layoutAt(320);
        auto updated=sensor.sample(f.weather,f.button,f.root,f.panel);
        sensor.observe(f.weather,f.button,f.root,f.panel);
        if (!updated || std::abs(updated->area.width-130)>1 || sensor.measurement() || sensor.measuredGap()!=0 || f.panel.Width()!=136) return 29;
    }
    screen.remove(); screen.remove(); sensor.reset();
    if (f.panel.Width()!=136) return 62;
    f.layoutAt(320);
    auto after=watcher::bounds(f.weather,f.root);
    if (f.root.Children().Size()!=2 || f.panel.Children().Size()!=1 || f.weather.Children().Size()!=1 ||
        std::abs(before.x-after.x)>0.5 || std::abs(before.width-after.width)>0.5) return 25;
    if (scenario=="remove") {
        Canvas foreign; foreign.Name(Marker); f.panel.Children().Append(foreign);
        if (screen.draw(*region,f.weather,value,0)) return 26;
        screen.remove();
        if (f.panel.Children().Size()!=2 || f.panel.Children().GetAt(1)!=foreign) return 27;
    }
    return 0;
}
int main(int argc,char** argv) {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    try {
        auto manager=Hosting::WindowsXamlManager::InitializeForCurrentThread();
        const std::string_view scenario=argc==2?argv[1]:"collection";
        const int result=scenario=="composition-track"?testCompositionTrack():
                         scenario=="composition-mixed-track"?testCompositionMixedTrack():
                         scenario=="composition-normal"?testCompositionNormal():
                         scenario=="composition-mosaic"?testCompositionMosaic():
                         scenario=="composition-host"?testCompositionHost():
                         scenario=="mixed-track"?testMixedTrack():
                         scenario=="desktop-track"?testDesktopTrack():
                         scenario=="taskbar-local-normal"?testTaskbarLocal(false):
                         scenario=="taskbar-local-mosaic"?testTaskbarLocal(true):
                         scenario=="taskbar"?testTaskbar():scenario=="vertical"?testVertical():scenario=="left-task-gap"?testLeftTaskGap():scenario=="gap-overlay"?testGapOverlay():scenario=="native-rich"?testNativeRich():scenario=="discovery"?testDiscovery():scenario=="raster"?testRaster():scenario=="peer-fallback"?testPeerFallback():scenario=="read-only"?testReadOnlyWatcher():scenario=="native-baseline"?testNativeBaseline():exercise(scenario);
        if (result) std::cerr<<"Weather display assertion "<<result<<" failed\n";
        manager.Close(); return result;
    } catch (winrt::hresult_error const& e) {
        std::wcerr<<L"Local XAML host: "<<std::hex<<e.code().value<<L" "<<e.message().c_str()<<L"\n"; return 3;
    } catch (std::exception const& e) { std::cerr<<e.what()<<"\n"; return 4; }
}

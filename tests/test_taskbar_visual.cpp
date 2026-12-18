#include "../src/ui/taskbar/layer.h"
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include <iostream>
#include <string_view>

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
struct Fixture {
    HWND window{};
    Hosting::DesktopWindowXamlSource island;
    Grid root,button,panel,widget,start;
    TextBlock title,message;
    // Optional test-only native object provider. Real Explorer versions can
    // decline this request, which is covered by the source-list test.
    HWND provider{};
    winrt::com_ptr<::IUnknown> providerObject;
    static LRESULT CALLBACK providerProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        if (msg==WM_GETOBJECT && static_cast<DWORD>(lp)==static_cast<DWORD>(OBJID_NATIVEOM)) {
            auto object=reinterpret_cast<IUnknown*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
            if (object) return LresultFromObject(IID_IUnknown,wp,object);
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    explicit Fixture(bool withWidget=true,bool expose=false) {
        window=CreateWindowExW(0,L"STATIC",L"MosaicTaskbar XAML layout test",WS_POPUP,0,0,400,80,
                              nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        winrt::check_bool(window!=nullptr);
        auto native=island.as<IDesktopWindowXamlSourceNative>();
        if (expose) {
            WNDCLASSW wc{};
            wc.lpfnWndProc=providerProc;
            wc.hInstance=GetModuleHandleW(nullptr);
            wc.lpszClassName=L"MosaicTestBridge";
            winrt::check_bool(RegisterClassW(&wc)!=0 || GetLastError()==ERROR_CLASS_ALREADY_EXISTS);
            provider=CreateWindowExW(0,wc.lpszClassName,L"",WS_CHILD|WS_VISIBLE,0,0,400,80,
                                     window,nullptr,wc.hInstance,nullptr);
            winrt::check_bool(provider!=nullptr);
            providerObject=island.as<::IUnknown>();
            SetWindowLongPtrW(provider,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(providerObject.get()));
        }
        winrt::check_hresult(native->AttachToWindow(provider?provider:window));
        HWND child{};
        winrt::check_hresult(native->get_WindowHandle(&child));
        winrt::check_bool(SetWindowPos(child,nullptr,0,0,400,80,SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW));
        root.Width(320); root.Height(48);
        button.Width(272); button.Height(48); button.HorizontalAlignment(HorizontalAlignment::Left);
        start.Name(L"LaunchListButton"); Automation::AutomationProperties::SetAutomationId(start,L"StartButton"); start.Width(48); start.Height(40);
        start.HorizontalAlignment(HorizontalAlignment::Right);
        panel.Name(L"ExperienceToggleButtonRootPanel"); panel.Width(136);
        panel.HorizontalAlignment(HorizontalAlignment::Left);
        widget.Name(L"AugmentedEntryPointContentGrid"); widget.Width(136); widget.Height(40);
        widget.HorizontalAlignment(HorizontalAlignment::Left);
        StackPanel stack;
        title.Text(L"23°C"); title.FontSize(14); title.Foreground(Media::SolidColorBrush({255,255,255,255}));
        message.Text(L"Sunny"); message.FontSize(11); message.Foreground(Media::SolidColorBrush({255,160,160,160}));
        stack.Children().Append(title); stack.Children().Append(message);
        widget.Children().Append(stack);
        panel.Children().Append(widget); button.Children().Append(panel);
        if (withWidget) {
            root.Children().Append(button); root.Children().Append(start);
        }
        island.Content(root);
        layoutAt(320);
    }
    ~Fixture() {
        if (provider) SetWindowLongPtrW(provider,GWLP_USERDATA,0);
        island.Close(); DestroyWindow(window);
    }
    void layoutAt(float width) {
        root.Width(width); root.Measure({width,48}); root.Arrange({0,0,width,48}); root.UpdateLayout();
    }
};
int testCompositionTrack() {
    using namespace taskbar_visual;
    Fixture left(false),right(false);
    for (auto* f:{&left,&right}) {
        f->start.Width(200);f->root.Children().Append(f->start);f->layoutAt(320);
    }
    taskbar::HostLayout a,b;
    const auto epoch=Clock::now()-std::chrono::seconds(2);
    taskbar_ipc::Display value{taskbar_ipc::Mode::normal,std::wstring(60,L'W'),L"Info"};
    unsigned request=1;
    auto paint=[&](Fixture& f,taskbar::HostLayout& state,double x) {
        f.layoutAt(320);
        auto view=taskbar::measure(f.root);
        // Simulate two equal taskbars without preassigning a Mapping to the Grid.
        const std::vector<taskbar::Bar> bars{{1,10,{-320,0,320,48},false,true,0},
                                             {2,20,{0,0,320,48},true,true,1}};
        taskbar::Evidence e;
        e.host={0,0,320,48};
        if (!state.binding) e.anchors={{{x+160,4,40,40},{120,0,200,48}}};
        view.barCount=2;
        view.identity=taskbar::identify(bars,e,state.binding);
        return state.render(f.root,view,{{{},{},value},epoch,request},true);
    };
    for (int i=0;i<6;++i) {paint(right,b,0);paint(left,a,-320);}
    if (!paint(right,b,0) || paint(left,a,-320) || a.pending.front().length!=120 || b.pending.front().length!=120 ||
        a.screens[0] || !b.screens[0] || b.first!=3) return 260;
    auto& track=b.screens[0]->titleTrack();
    auto data=b.screens[0]->titleData();
    auto viewport=track.element(),moving=track.animationTarget();
    if (track.element().Offset().x!=0 || viewport.Size().x!=120 || !viewport.Clip() ||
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
    if (a.binding || !b.binding || b.binding->window!=2) return 367;
    if (!paint(right,b,0) || track.element().Offset().x!=0 || track.origin()!=epoch) return 265;
    ++request;
    value={taskbar_ipc::Mode::mosaic,L"深圳跨屏点阵长文字滚动测试",L""};
    if (!paint(right,b,0) || !b.screens[0]->dotTrack().scrolling()) return 266;
    auto dot=b.screens[0]->dotIdentity();
    right.start.Width(210);
    if (!paint(right,b,0) || b.screens[0]->dotIdentity()!=dot ||
        b.screens[0]->dotTrack().origin()!=epoch) return 267;
    b.clear();
    return Preview::GetElementChildVisual(right.root) || right.root.Children().Size()!=1?268:0;
}
int testIslandLinks() {
    using namespace taskbar;
    Fixture a(false),b(false),c(false);
    IslandLinks links;
    // Source can precede Content. A frame-only traversal may never see it.
    b.island.Content(nullptr);
    links.remember(c.island);
    links.remember(b.island);
    links.remember(a.island);
    links.remember(b.island);
    b.island.Content(b.root);
    Lifecycle lifetime;
    std::vector<Bar> bars;
    Fixture* fixtures[]={&a,&b,&c};
    for (unsigned i=0;i<3;++i) {
        auto& f=*fixtures[i];
        f.root.Children().Append(f.start);
        f.layoutAt(320);
        bars.push_back({reinterpret_cast<uintptr_t>(f.window),10+i,
            {double(i)*320-640,1032,320,48},i==2,true,i});
    }
    lifetime.refresh(bars);
    std::array<std::shared_ptr<int>,3> leases;
    for (unsigned i:{1u,0u,2u}) {
        auto& f=*fixtures[i];
        leases[i]=std::make_shared<int>();
        IslandTrace trace;
        const auto child=links.find(f.start,&trace);
        if (trace.matched!=1 || trace.hr!=S_OK) return 376;
        if (!child || taskbarAncestor(child)!=f.window) return 371;
        auto view=measure(f.root,links.find(f.root),&lifetime,leases[i]);
        if (!view.identity.bar || view.identity.bar->window!=bars[i].window ||
            view.identity.bar->index!=i || std::wstring_view(view.source)!=L"island-hwnd") return 372;
    }
    // Model a native bridge snapshot with a real Island child and verify
    // the ancestor chain rather than accepting the rectangle alone.
    Lifecycle viaBridge;
    auto linked=bars[1];
    linked.bridge=reinterpret_cast<uintptr_t>(links.find(b.root));
    viaBridge.refresh({linked});
    auto verified=measure(b.root,links.find(b.root),&viaBridge,leases[1]);
    if (std::wstring_view(verified.source)!=L"bridge-hwnd") return 378;
    // Exercise the same XAML layout path without supplying an Island source.
    // Keep the actual XAML geometry, substituting only the native observations.
    Lifecycle reverse;
    auto scale=b.root.XamlRoot().RasterizationScale();
    auto local=watcher::bounds(b.start,b.root);
    for (auto& bar:bars) {
        bar.client.x=(double(bar.index)-2)*320*scale;
        bar.client.width=320*scale;
        bar.client.height=48*scale;
    }
    reverse.refresh(bars);
    std::vector<NativeStart> samples;
    for (auto const& bar:bars) {
        auto const& c=bar.client;
        const double x=bar.index==1?local.x:20;
        samples.push_back({bar,{c.x+x*scale,c.y+local.y*scale,local.width*scale,local.height*scale}});
    }
    reverse.publishStarts(samples);
    auto middle=measure(b.root,nullptr,&reverse,leases[1]);
    if (!middle.identity.bar || middle.identity.bar->window!=bars[1].window ||
        std::wstring_view(middle.source)!=L"native-start") return 374;
    auto right=measure(c.root,nullptr,&reverse,leases[2],false,
        {bars[2].window,100*scale,1032+20*scale,100,20});
    if (!right.identity.bar || right.identity.bar->window!=bars[2].window ||
        std::wstring_view(right.source)!=L"pointer-hwnd") return 375;
    Grid replacement;
    b.island.Content(replacement);
    if (taskbarAncestor(links.find(replacement))!=b.window) return 373;
    return 0;
}
int testNativeDesktop() {
    using namespace taskbar;
    using taskbar_ipc::Mode;
    auto started=HostLayout::Clock::now();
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
        Bar bar{reinterpret_cast<uintptr_t>(h),10+i,{x,y,w,48},i==2,true,i};
        auto& surface=hosts[i];
        surface.attach(bar,compositor);
        layout::Box start{x+w/2-120,y,45,48};
        auto slots=nativeSections(bar,1,true,start,{{x+w-180,y,180,48}});
        if (slots.size()!=2 || slots[1].along+slots[1].length>w-180) return 401;
        if (!surface.paint(bar,1,true,slots,data,false) || surface.layout.visibleMask!=3 ||
            surface.layout.first!=2*i+1 || !surface.owns(h)) return 402;
        auto region=CreateRectRgn(0,0,0,0);
        if (!region) return 408;
        bool safe=GetWindowRgn(surface.child,region)!=ERROR && PtInRegion(region,10,20) &&
            !PtInRegion(region,int(w/2),20) && !PtInRegion(region,int(w)-10,20);
        DeleteObject(region);
        if (!safe) return 409;
        if (!surface.observation.expired() || !surface.layout.screens[1]->dotIdentity()) return 403;
    }
    if (HostLayout::Clock::now()-started>=std::chrono::seconds(2)) return 404;
    auto& s=hosts[1];
    auto id=s.layout.screens[1]->dotIdentity();
    HostLayout measured;
    measured.pending=s.layout.pending;
    measured.pending[0].length-=24;
    auto token=std::make_shared<int>();
    s.refine(measured,{parents.windows[1],s.bar.client,-1920,1032,1,false,1},true,false,token);
    if (!s.paint(s.bar,1,true,{},data,false) || s.layout.pending!=measured.pending ||
        s.layout.screens[1]->dotIdentity()!=id) return 405;
    token.reset();
    if (s.paint(s.bar,1,true,{},data,false) || s.layout.visibleMask) return 406;
    auto left=nativeSections(s.bar,1,false,{-1920,1032,45,48},{{-1875,1032,200,48}});
    if (left.size()!=1 || left.front().along!=245) return 407;
    return 0;
}
int testColdBridges() {
    using namespace taskbar;
    Fixture a(false,true),b(false,true),c(false,true);
    Fixture* fixtures[]={&a,&b,&c};
    std::vector<Bar> bars;
    for (unsigned i=0;i<3;++i) {
        auto& f=*fixtures[i];
        f.start.HorizontalAlignment(HorizontalAlignment::Center);
        f.root.Children().Append(f.start);
        f.layoutAt(320);
        const auto scale=f.root.XamlRoot().RasterizationScale();
        Bar bar{reinterpret_cast<uintptr_t>(f.window),10+i,
            {(double(i)-2)*320*scale,1032,320*scale,48*scale},i==2,true,i,GetCurrentThreadId()};
        bar.bridge=reinterpret_cast<uintptr_t>(f.provider);
        bars.push_back(bar);
    }
    using taskbar_ipc::Mode;
    taskbar_ipc::Frame frameData{{{Mode::normal,L"a",L"g"},{Mode::mosaic,L"z",L""},
        {Mode::mosaic,L"v",L""},{Mode::mosaic,L"h",L""},
        {Mode::mosaic,L"dd",L""},{Mode::mosaic,L"hh",L""}},HostLayout::Clock::now(),1};
    Lifecycle life;
    life.refresh(bars);
    IslandLinks links;
    if (links.contentFor(bars[0])) return 380;
    // No source callbacks. Obtain all three from their HWND, in a different
    // order from physical numbering, then exercise the weak cache below.
    for (unsigned i:{2u,0u,1u}) {
        HRESULT hr=S_FALSE;
        if (links.contentFor(bars[i],true,&hr)!=fixtures[i]->root) {
            std::cerr<<"native model hr="<<std::hex<<hr<<std::endl;
            return 390;
        }
    }
    auto wrong=bars[0]; wrong.bridge=bars[1].bridge;
    if (links.contentFor(wrong) || life.missing(GetCurrentThreadId()).size()!=3) return 381;
    std::array<std::shared_ptr<int>,3> leases;
    std::array<HostLayout,3> layouts;
    for (unsigned pass=0;pass<4;++pass) {
        Sleep(40);
        for (auto const& bar:bars) {
            auto i=bar.index;
            auto content=links.contentFor(bar);
            if (!content || content!=fixtures[i]->root) return 382;
            auto grid=scan(content).host;
            if (!grid || grid!=fixtures[i]->root) return 383;
            if (!pass) leases[i]=std::make_shared<int>();
            auto view=measure(grid,links.find(grid),&life,leases[i]);
            if (std::wstring_view(view.source)!=L"bridge-hwnd") return 384;
            auto& layout=layouts[i];
            bool shown=layout.render(grid,view,frameData,true);
            life.progress(leases[i],shown);
            if (pass==3 && (!shown || layout.visibleMask!=3 || layout.first!=2*i+1)) return 385;
        }
    }
    auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(HostLayout::Clock::now()-life.started);
    std::cout<<"3 test native providers, 6 slots: "<<elapsed.count()<<" ms"<<std::endl;
    if (life.progress().shown!=3 || !life.missing(GetCurrentThreadId()).empty() ||
        elapsed>=std::chrono::seconds(2)) return 386;
    for (auto& layout:layouts) layout.clear();
    leases[1].reset();
    if (life.progress().shown!=2 || life.missing(GetCurrentThreadId()).size()!=1) return 387;
    b.island.Content(nullptr);
    if (links.contentFor(bars[1])) return 388;
    b.island.Content(b.root);
    return links.contentFor(bars[1])==b.root?0:389;
}
int testThreeDisplays() {
    using namespace taskbar;
    std::vector<Bar> bars{{3,30,{0,1032,1920,48},true,true},
                          {2,20,{-1920,1032,1920,48},false,true},
                          {1,10,{-3000,1872,1080,48},false,true}};
    auto order=readingOrder({{0,0,1920,1080},{-1920,0,1920,1080},{-3000,0,1080,1920}});
    for (unsigned i=0;i<order.size();++i) bars[order[i]].index=i;
    using taskbar_ipc::Mode;
    taskbar_ipc::Frame frameData{{{Mode::normal,L"a",L"g"},{Mode::mosaic,L"z",L""},
        {Mode::mosaic,L"v",L""},{Mode::mosaic,L"h",L""},
        {Mode::mosaic,L"dd",L""},{Mode::mosaic,L"hh",L""}},HostLayout::Clock::now(),1};
    // Supply a primary HWND once. The two 1920-wide hosts have no usable
    // screen coordinates. B must get the remaining slot after C binds.
    Lifecycle lifetime;
    lifetime.refresh(bars);
    std::array<std::shared_ptr<int>,4> leases{};
    for (auto& lease:leases) lease=std::make_shared<int>();
    for (auto const& b:bars) {
        Fixture f(false);
        f.start.HorizontalAlignment(HorizontalAlignment::Center);
        f.root.Children().Append(f.start);f.layoutAt(320);
        HostLayout state;
        bool shown=false;
        for (int i=0;i<6;++i) {
            auto view=measure(f.root);
            view.barCount=3;
            Evidence e;e.host={0,0,b.client.width,b.client.height};
            if (!i && b.primary) e.window=b.window;
            e.anchors.resize(b.window==1?3:7,{{0,0,20,20},{}});
            view.identity=lifetime.bind(leases[b.window],e,0,true).identity;
            if (!i && b.window==2 && std::wstring_view(view.identity.method)!=L"unique-remaining") return 370;
            shown=state.render(f.root,view,frameData,true);
        }
        if (!shown || state.visibleMask!=3 || state.first!=2*b.window-1) return 368;
        if ((b.window==1)!=bool(state.screens[0]->titleData()) ||
            !state.screens[1]->dotIdentity() || (b.window!=1 && !state.screens[0]->dotIdentity())) return 369;
        state.clear();
    }
    return 0;
}
int testCompositionMixedTrack() {
    using namespace taskbar_visual;
    Fixture f(false);f.root.Children().Append(f.start);f.layoutAt(320);
    Host host;if (!host.ensure(f.root)) return 270;
    Screen screen(host.element());
    const taskbar::Section vertical{0,0,88,48,1.5,true};
    const auto epoch=Clock::now()-std::chrono::seconds(1);
    if (!screen.draw(vertical,{taskbar_ipc::Mode::normal,L"ABCDEFGHIJKLMNO",L"状态"},false,epoch) ||
        screen.titleTrack().element().Offset().y!=0 ||
        screen.titleTrack().element().Size().y!=88 || !screen.titleTrack().scrolling()) return 271;
    if (!screen.draw(vertical,{taskbar_ipc::Mode::mosaic,L"混合屏幕跨屏点阵",L""},false,epoch) ||
        screen.dotTrack().element().Offset().y!=0 || !screen.dotTrack().scrolling() ||
        screen.dotTrack().origin()!=epoch) return 272;
    host.hide();screen.hide();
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
    Fixture f(false);
    f.start.Width(200);f.root.Children().Append(f.start);f.layoutAt(320);
    taskbar::HostLayout state;
    taskbar_ipc::Display value{taskbar_ipc::Mode::normal,L"😄",L""};
    auto step=[&]{return state.render(f.root,taskbar::measure(f.root),{{value},{},1},true);};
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
    NormalVisual rows(state.layer.element().Compositor());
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
    Fixture f(false);f.root.Children().Append(f.start);f.layoutAt(320);
    Host host;if (!host.ensure(f.root)) return 352;
    MosaicVisual visual(host.element().Compositor());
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
    host.detach();return 0;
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
        mosaic.element().Shapes().Size()<2 || mosaic.element().Size().y!=38 ||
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
    const auto child=taskbar::islandWindow(f.island);
    if (!child || taskbar::taskbarAncestor(child)!=f.window ||
        taskbar::taskbarAncestor(taskbar::islandWindow(g.island))!=g.window) return 365;
    if (taskbar::islandWindow(f.root)) return 366;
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
// Real XAML Island taskbar with no StartButton at cold start. Even an
// empty but recognized taskbar repeater remains a valid native host.
int testTaskbarLifecycle(bool dots) {
    using namespace taskbar;
    Fixture f(false);
    f.root.Name(L"TaskbarFrame");
    Grid host,repeater,app,tray;
    host.Name(L"RootGrid");
    tray.Name(L"SystemTrayFrameGrid");tray.Width(40);
    tray.HorizontalAlignment(HorizontalAlignment::Right);
    host.Children().Append(tray);f.root.Children().Append(host);
    f.layoutAt(320);
    auto early=scan(f.root);
    if (early.host!=host || early.trays.size()!=1) return 280;
    repeater.Name(L"TaskbarFrameRepeater");host.Children().Append(repeater);
    app.Name(L"TaskListButton");app.Width(40);app.HorizontalAlignment(HorizontalAlignment::Left);
    app.Margin({160,0,0,0});repeater.Children().Append(app);
    f.layoutAt(320);
    auto found=scan(f.root);auto initial=measure(host);
    if (found.host!=host || initial.native.start || initial.native.task!=app ||
        !initial.native.structure || !initial.native.ready()) return 281;
    HostLayout state;
    const auto epoch=HostLayout::Clock::now()-std::chrono::seconds(1);
    const auto value=dots?taskbar_ipc::Display{taskbar_ipc::Mode::mosaic,
        L"任务栏完全独立显示跨屏点阵滚动测试长文字无需开始按钮",L""}:
        taskbar_ipc::Display{taskbar_ipc::Mode::normal,
        L"Normal without StartButton, independent taskbar host and long desktop track",L"OK"};
    auto step=[&] {f.layoutAt(320);return state.render(host,measure(host),{{value},epoch,1},true);};
    for (int i=0;i<5;++i) step();
    if (!step() || state.space.available!=std::vector<Interval>{{0,160},{200,280}} ||
        state.pending.size()!=2 || host.Children().Size()!=2 ||
        !taskbar_visual::Preview::GetElementChildVisual(host)) return 282;
    auto root=state.layer.element();
    auto& track=dots?state.screens[0]->dotTrack():state.screens[0]->titleTrack();
    auto first=track.element();
    auto shape=state.screens[0]->dotIdentity();auto data=state.screens[0]->titleData();
    if (!track.scrolling() || track.origin()!=epoch) return 283;
    // Start appears late, then both native buttons disappear; the structural
    // taskbar still owns its content and geometry.
    f.start.Width(40);f.start.HorizontalAlignment(HorizontalAlignment::Left);
    f.start.Margin({120,0,0,0});repeater.Children().Append(f.start);
    if (!step() || state.space.available!=std::vector<Interval>{{0,120},{200,280}} ||
        state.layer.element()!=root || track.element()!=first) return 284;
    app.Visibility(Visibility::Collapsed);f.start.Visibility(Visibility::Collapsed);
    if (!step() || state.space.available!=std::vector<Interval>{{0,280}} ||
        !measure(host).native.ready() || measure(host).native.start ||
        measure(host).native.task || state.layer.element()!=root ||
        (dots?state.screens[0]->dotIdentity()!=shape:state.screens[0]->titleData()!=data)) return 285;
    app.Visibility(Visibility::Visible);
    if (!step() || state.pending.size()!=2 || track.origin()!=epoch ||
        state.layer.element()!=root) return 286;
    // Full occlusion does not release the native host or mutate native XAML.
    Grid block;block.Name(L"SearchBox");block.Width(320);host.Children().Append(block);
    if (step() || root.Opacity()!=0) return 287;
    host.Children().RemoveAt(2);
    if (!step() || root.Opacity()!=1 || track.origin()!=epoch ||
        (dots?state.screens[0]->dotIdentity()!=shape:state.screens[0]->titleData()!=data)) return 288;
    state.clear();state.clear();
    if (taskbar_visual::Preview::GetElementChildVisual(host) ||
        host.Children().Size()!=2 || repeater.Children().Size()!=2) return 289;
    // A replacement host can mount the same IPC frame without a fresh message.
    Grid replacement;replacement.Name(L"RootGrid");
    Grid newRepeater;newRepeater.Name(L"TaskbarFrameRepeater");
    replacement.Children().Append(newRepeater);
    f.root.Children().Clear();f.root.Children().Append(replacement);f.layoutAt(320);
    if (scan(f.root).host!=replacement || !measure(replacement).native.ready()) return 290;
    bool shown=false;for (int i=0;i<5;++i) shown=state.render(replacement,measure(replacement),{{value},epoch,1},true);
    if (!shown || state.layer.element()==root || state.pending[0].length!=160) return 291;
    state.clear();
    return taskbar_visual::Preview::GetElementChildVisual(replacement)?292:0;
}
int testTaskbarOccupancy() {
    using namespace taskbar;
    Fixture f(false);f.root.Name(L"RootGrid");
    auto place=[&](FrameworkElement const& e,double x,double w) {
        e.HorizontalAlignment(HorizontalAlignment::Left);e.Margin({x,0,0,0});
        e.Width(w);e.Height(40);f.root.Children().Append(e);
    };
    place(f.start,100,40);
    Grid app;app.Name(L"TaskListButton");place(app,140,40);
    Button search;search.Opacity(0);place(search,180,20);
    Grid tray;tray.Name(L"SystemTrayFrameGrid");place(tray,280,40);
    f.layoutAt(320);
    auto found=scan(f.root);
    if (found.host!=f.root || found.trays.size()!=1 || found.trays.front()!=tray) return 293;
    const auto native=measure(f.root);
    const auto before=watcher::bounds(f.start,f.root);
    HostLayout state;
    taskbar_ipc::Display value{taskbar_ipc::Mode::normal,L"Title",L"Info"};
    auto step=[&]{f.layoutAt(320);return state.render(f.root,measure(f.root),{{value},{},1},true);};
    for (int i=0;i<5;++i) step();
    if (!step() || state.space.available!=std::vector<Interval>{{0,100},{200,280}} ||
        state.pending[0].length!=100 || state.pending[1].length!=80 ||
        state.screens[0]->titleTrack().scrolling() || f.root.Children().Size()!=4) return 294;
    auto root=state.layer.element();
    Grid widgets;widgets.Name(L"WidgetsButton");place(widgets,0,64);
    if (!step() || state.space.available!=std::vector<Interval>{{64,100},{200,280}} ||
        state.layer.element()!=root) return 295;
    search.Visibility(Visibility::Collapsed);widgets.Visibility(Visibility::Collapsed);
    if (!step() || state.space.available!=std::vector<Interval>{{0,100},{180,280}}) return 296;
    // An inert enterprise Widgets placeholder must not consume the left slot.
    widgets.Visibility(Visibility::Visible);widgets.IsHitTestVisible(false);widgets.Opacity(0);
    f.layoutAt(320);
    const taskbar_ipc::Display dots{taskbar_ipc::Mode::mosaic,L"晴朗",L""};
    auto send=[&](std::vector<taskbar_ipc::Display> items) {
        return state.render(f.root,measure(f.root),{std::move(items),{},2},true);
    };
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
    widgets.Visibility(Visibility::Collapsed);
    state.clear();f.layoutAt(320);
    const auto after=watcher::bounds(f.start,f.root);
    if (f.root.Children().Size()!=5 || before.x!=after.x || before.width!=after.width ||
        f.start.Width()!=40 || app.Width()!=40 || taskbar_visual::Preview::GetElementChildVisual(f.root)) return 297;
    TrayRegistry registry;
    Mapping second{nullptr,{-1600,900,1600,60},-1600,900,1.25,false};
    registry.update(&f,layout::Box{-200,900,200,60});
    registry.update(&state,layout::Box{1700,900,220,60});
    std::vector<layout::Box> boxes;registry.project(second,boxes);
    if (boxes.size()!=1 || boxes[0].x!=1120 || boxes[0].width!=160) return 298;
    registry.update(&f,{});boxes.clear();registry.project(second,boxes);
    if (!boxes.empty()) return 299;
    Mapping first{nullptr,{0,900,1600,60},0,900,1.25,true};
    Surface local;local.client={0,0,1280,48};
    trays.update(&f,layout::Box{-200,900,200,60});trays.update(&state,layout::Box{1450,900,150,60});
    constrain(local,{first,second});trays.update(&f,{});trays.update(&state,{});
    return !local.map && subtract(local.client,local.native.boxes,false).available==std::vector<Interval>{{0,1120}}?0:300;
}
int testTaskbarVertical() {
    using namespace taskbar;
    Fixture f(false);f.root.Name(L"TaskbarFrame");f.root.Width(48);f.root.Height(320);
    Grid repeater,app,tray;repeater.Name(L"TaskbarFrameRepeater");
    app.Name(L"TaskListButton");app.Width(48);app.Height(40);
    app.VerticalAlignment(VerticalAlignment::Top);app.Margin({0,120,0,0});
    tray.Name(L"SystemTrayFrameGrid");tray.Height(40);tray.VerticalAlignment(VerticalAlignment::Bottom);
    repeater.Children().Append(app);f.root.Children().Append(repeater);f.root.Children().Append(tray);
    auto arrange=[&]{f.root.Measure({48,320});f.root.Arrange({0,0,48,320});f.root.UpdateLayout();};
    arrange();
    HostLayout state;
    const auto epoch=HostLayout::Clock::now()-std::chrono::seconds(2);
    taskbar_ipc::Display value{taskbar_ipc::Mode::normal,L"ABCDEFGHIJKLMNOPQRSTUVWXYZ",L"深圳"};
    bool centered=true;
    auto step=[&]{arrange();return state.render(f.root,measure(f.root),{{value},epoch,centered?1u:2u},centered);};
    for(int i=0;i<5;++i) step();
    if (!step() || !state.vertical || state.pending.size()!=2 ||
        state.space.available!=std::vector<Interval>{{0,120},{160,280}} ||
        state.screens[0]->titleTrack().element().Offset().y!=0 ||
        !state.screens[0]->titleTrack().scrolling()) return 301;
    auto root=state.layer.element();
    value={taskbar_ipc::Mode::mosaic,L"深圳天气晴朗点阵垂直滚动测试",L""};
    if (!step() || state.layer.element()!=root || !state.screens[0]->dotTrack().scrolling()) return 302;
    const auto clip=state.screens[0]->dotTrack().element();
    if (clip.Size().x!=38 || clip.Offset().x!=5 || clip.Offset().y!=0 || clip.Size().y!=119 ||
        state.screens[0]->dotTrack().element().Offset().y!=0) return 303;
    centered=false;app.Margin({0,0,0,0});
    if (!step() || state.space.available!=std::vector<Interval>{{40,280}} ||
        state.screens[0]->dotTrack().element()!=clip || clip.Offset().y!=40 ||
        state.screens[0]->dotTrack().origin()!=epoch) return 304;
    state.clear();
    return f.root.Children().Size()==2 && !taskbar_visual::Preview::GetElementChildVisual(f.root)?0:305;
}
int testTaskbarDiscovery() {
    using namespace taskbar;
    Fixture f(false);f.root.Name(L"TaskbarFrame");
    Grid host,repeater;host.Name(L"RootGrid");f.root.Children().Append(host);f.layoutAt(320);
    if (scan(f.root).host!=host || !measure(host).native.ready()) return 306;
    Grid panel;
    std::array<Grid,3> grids{};
    for (auto& grid:grids) {
        Grid frameNode;frameNode.Name(L"TaskbarFrame");
        grid.Name(L"RootGrid");
        Grid buttons;buttons.Name(L"TaskbarFrameRepeater");
        grid.Children().Append(buttons);
        frameNode.Children().Append(grid);
        panel.Children().Append(frameNode);
    }
    auto multi=scan(panel);
    if (multi.hosts.size()!=3 || !std::equal(grids.begin(),grids.end(),multi.hosts.begin())) return 377;
    Retry retry;auto now=Retry::Clock::now();
    if (!retry.due(now)) return 307;
    retry.scanned(now,false);
    if (retry.due(now) || !retry.due(now+std::chrono::milliseconds(50))) return 308;
    repeater.Name(L"TaskbarFrameRepeater");host.Children().Append(repeater);f.layoutAt(320);
    if (scan(f.root).host!=host || !measure(host).native.structure ||
        measure(host).native.start || measure(host).native.task) return 309;
    retry.scanned(now+std::chrono::seconds(1),true);
    if (retry.due(now+std::chrono::hours(1))) return 310;
    retry.reset();
    for (unsigned i=0;i<Retry::delays.size();++i) {
        now+=std::chrono::seconds(30);
        if (!retry.due(now)) return 311;
        retry.scanned(now,false);
    }
    return retry.due(now+std::chrono::hours(1))?312:0;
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
int main(int argc,char** argv) {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    try {
        auto manager=Hosting::WindowsXamlManager::InitializeForCurrentThread();
        const std::string_view scenario=argc==2?argv[1]:"";
        const int result=scenario=="mosaic-emoji"?testMosaicEmoji():
                         scenario=="composition-emoji"?testCompositionEmoji():
                         scenario=="composition-track"?testCompositionTrack():
                         scenario=="native-desktop"?testNativeDesktop():
                         scenario=="cold-bridges"?testColdBridges():
                         scenario=="island-links"?testIslandLinks():
                         scenario=="three-displays"?testThreeDisplays():
                         scenario=="composition-mixed-track"?testCompositionMixedTrack():
                         scenario=="composition-normal"?testCompositionNormal():
                         scenario=="composition-mosaic"?testCompositionMosaic():
                         scenario=="composition-host"?testCompositionHost():
                         scenario=="taskbar-local-normal"?testTaskbarLifecycle(false):
                         scenario=="taskbar-local-mosaic"?testTaskbarLifecycle(true):
                         scenario=="taskbar"?testTaskbarOccupancy():
                         scenario=="vertical"?testTaskbarVertical():
                         scenario=="discovery"?testTaskbarDiscovery():
                         scenario=="raster"?testRaster():1;
        if (result) std::cerr<<"Taskbar display assertion "<<result<<" failed\n";
        manager.Close();return result;
    } catch (winrt::hresult_error const& e) {
        std::wcerr<<L"Local XAML host: "<<std::hex<<e.code().value<<L" "<<e.message().c_str()<<L"\n";return 3;
    } catch (std::exception const& e) {std::cerr<<e.what()<<"\n";return 4;}
}

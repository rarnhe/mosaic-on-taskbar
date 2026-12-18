struct DesktopHosts {
    std::map<uintptr_t,std::unique_ptr<taskbar::DesktopSurface>> items;
    Windows::UI::Composition::Compositor compositor{nullptr};
    DispatcherTimer timer{nullptr};
    event_token token{};
    bool busy=false;
    unsigned shownCount=0;
    void reset() {
        if (timer) {timer.Stop();timer.Tick(token);timer=nullptr;}
        items.clear();compositor=nullptr;shownCount=0;
    }
    void tick(bridge::Runtime& runtime) {
        if (busy || runtime.stopping()) return;
        busy=true;
        struct Scope {bool& b;~Scope(){b=false;}} scope{busy};
        auto bars=taskbar::nativeBars();
        std::erase_if(bars,[](auto const& bar){return !bar.active || bar.thread!=GetCurrentThreadId();});
        std::erase_if(items,[&](auto const& pair){
            return std::none_of(bars.begin(),bars.end(),[&](auto const& bar){
                return taskbar::sameBar(pair.second->bar,bar) &&
                    pair.second->owns(reinterpret_cast<HWND>(bar.window));
            });
        });
        auto frame=runtime.frame();
        const bool centered=taskbar::centeredBar();
        const bool light=taskbar::systemOption(L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"SystemUsesLightTheme",false);
        unsigned shown=0;
        for (auto const& b:bars) try {
            auto parent=reinterpret_cast<HWND>(b.window);
            if (!items.contains(b.window)) {
                if (!compositor) compositor=Windows::UI::Composition::Compositor{};
                auto next=std::make_unique<taskbar::DesktopSurface>();
                next->attach(b,compositor);
                items.emplace(b.window,std::move(next));
            }
            auto& surface=*items.at(b.window);
            double scale=GetDpiForWindow(parent)/96.;
            if (scale<=0) scale=1;
            std::vector<taskbar::Section> initial;
            if (surface.observation.expired() || surface.aligned!=centered ||
                surface.dpiScale!=scale || !taskbar::sameRect(surface.bar.client,b.client,0)) {
                auto controls=taskbar::nativeControls(parent);
                auto sample=runtime.taskbars.sampledStart(b,controls);
                auto start=sample.value_or(b.startRect);
                initial=taskbar::nativeSections(b,scale,centered,start,controls);
            }
            if (surface.paint(b,scale,centered,std::move(initial),*frame,light)) ++shown;
            auto status=L"Taskbar desktop hwnd="+std::to_wstring(b.window)+
                L" layout="+(surface.observation.expired()?L"native":L"xaml")+
                L" firstRegion="+std::to_wstring(surface.layout.first)+
                L" visibleMask="+std::to_wstring(surface.layout.visibleMask)+
                L" request="+std::to_wstring(frame->request);
            if (surface.last!=status) {surface.last=status;Log(status);}
        } catch (...) {
            items.erase(b.window);
            LogException(L"Taskbar desktop surface");
        }
        if (!bars.empty() && !runtime.taskbars.missing(GetCurrentThreadId()).empty())
            RequestNativeProbe(runtime.shared_from_this());
        if (shownCount!=shown) {
            shownCount=shown;
            Log(L"Taskbar desktop displayed="+std::to_wstring(shown)+L"/"+std::to_wstring(bars.size())+
                L" runtimeMs="+std::to_wstring(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now()-runtime.taskbars.started).count()));
        }
    }
    void start(std::shared_ptr<bridge::Runtime> const& owner) {
        if (timer) return;
        timer=DispatcherTimer{};
        timer.Interval(std::chrono::milliseconds(100));
        token=timer.Tick([weak=std::weak_ptr(owner),this](auto const&,auto const&){
            try {if (auto active=weak.lock()) tick(*active);}
            catch (...) {LogException(L"Taskbar desktop tick");}
        });
        timer.Start();
    }
};
DesktopHosts& Desktop() {static thread_local DesktopHosts hosts;return hosts;}
class TaskbarWatch : public std::enable_shared_from_this<TaskbarWatch> {
public:
    TaskbarWatch(FrameworkElement const& target,std::shared_ptr<bridge::Runtime> const& owner)
        : anchor(make_weak(target)), runtime(owner) {}
    weak_ref<FrameworkElement> anchor;
    std::shared_ptr<taskbar::IslandLinks> islands;

    void listen(FrameworkElement const& target) {
        auto weak=weak_from_this();
        timer.Interval(std::chrono::milliseconds(taskbar::trayFrame(get_class_name(target),target.Name())?100:40));
        tickToken=timer.Tick([weak](auto const&, auto const&) {
            if (auto watch=weak.lock()) {
                try { watch->tick(); } catch (...) {
                    try { watch->state.clear(); } catch (...) { LogException(L"Taskbar overlay cleanup"); }
                    watch->retryAfter=std::chrono::steady_clock::now()+std::chrono::seconds(1);
                    LogException(L"Taskbar layout tick");
                }
            }
        });
        layoutToken=target.LayoutUpdated([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) watch->layoutChanged(); }
            catch (...) { LogException(L"Taskbar layout update"); }
        });
        unloadToken=target.Unloaded([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) {
                watch->suspended=true;
                watch->resetLayout();
                Log(L"Taskbar anchor unloaded");
            }} catch (...) { LogException(L"Taskbar anchor unload"); }
        });
        loadToken=target.Loaded([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) { watch->suspended=false; watch->start(); } }
            catch (...) { LogException(L"Taskbar anchor load"); }
        });
        if (target.try_as<Grid>() && !taskbar::trayFrame(get_class_name(target),target.Name())) {
            auto handler=Input::PointerEventHandler([weak](auto const&,Input::PointerRoutedEventArgs const& args) {
                try {
                    if (auto watch=weak.lock()) watch->observePointer(args);
                } catch (...) {} // optional read-only observation
            });
            movedToken=target.PointerMoved(handler);
            enteredToken=target.PointerEntered(handler);
        }
        start();
    }
    void close() {
        suspended=true;
        if (auto target=anchor.get()) {
            if (movedToken.value) {target.PointerMoved(movedToken);movedToken={};}
            if (enteredToken.value) {target.PointerEntered(enteredToken);enteredToken={};}
            if (layoutToken.value) { target.LayoutUpdated(layoutToken); layoutToken={}; }
            if (loadToken.value) { target.Loaded(loadToken); loadToken={}; }
            if (unloadToken.value) { target.Unloaded(unloadToken); unloadToken={}; }
        }
        if (tickToken.value) { timer.Tick(tickToken); tickToken={}; }
        resetLayout();
    }
    void start() {
        if (!active()) return;
        if (!suspended && !running && !changing) {
            timer.Start();
            running=true;
        }
    }
private:
    std::weak_ptr<bridge::Runtime> runtime;
    bool active() const {
        auto owner=runtime.lock();
        return owner && !owner->stopping();
    }
    event_token movedToken{},enteredToken{};
    taskbar::PointerHit hit{};
    void observePointer(Input::PointerRoutedEventArgs const& args) {
        if (suspended || hit.window || !active()) return;
        auto target=anchor.get();
        if (!target || args.Pointer().PointerDeviceType()!=Windows::Devices::Input::PointerDeviceType::Mouse) return;
        auto pos=args.GetCurrentPoint(target).Position();
        POINT pt{};
        if (!GetPhysicalCursorPos(&pt)) return;
        auto window=taskbar::taskbarAncestor(WindowFromPhysicalPoint(pt));
        if (window) hit={reinterpret_cast<uintptr_t>(window),double(pt.x),double(pt.y),pos.X,pos.Y};
    }
    DispatcherTimer timer;
    event_token tickToken{}, layoutToken{}, unloadToken{}, loadToken{};
    taskbar::HostLayout state;
    std::shared_ptr<int> lease;
    using Clock=std::chrono::steady_clock;
    Clock::time_point retryAfter{};
    bool running=false,suspended=false,changing=false;
    std::wstring lastStatus;
    unsigned probes=0;
    uint64_t lastRequest=0;
    Clock::time_point nextProbe{};
    bool reported=false;
    void pause() { timer.Stop(); running=false; }
    void resetLayout() {
        pause();lease.reset();state.clear();taskbar::trays.update(this,{});
        retryAfter={};lastStatus.clear();hit={};reported=false;probes=0;
    }
    void layoutChanged() { if (!changing && !suspended) start(); }
    void tick() {
        auto element=anchor.get();
        auto owner=runtime.lock();
        if (!element || !owner || owner->stopping() || suspended) {resetLayout();return;}
        auto now=Clock::now();
        if (changing || now<retryAfter) return;
        struct Guard { bool& flag;~Guard(){flag=false;} } guard{changing};
        changing=true;
        if (taskbar::trayFrame(get_class_name(element),element.Name())) {
            taskbar::trays.update(this,watcher::visible(element)?taskbar::projectedRect(element):std::nullopt);
            return;
        }
        auto host=element.try_as<Grid>();
        if (!lease) lease=std::make_shared<int>();
        auto frame=owner->frame();
        taskbar::IslandTrace trace;
        const auto island=islands->find(host,&trace);
        const auto view=taskbar::measure(host,island,&owner->taskbars,lease,frame->allowElimination,std::exchange(hit,taskbar::PointerHit{}));
        if (lastRequest!=frame->request) {
            lastRequest=frame->request;reported=false;probes=0;
        }
        if (!reported && view.barCount) {
            reported=true;
            std::wostringstream info;
            info<<L"Taskbar association sources="<<trace.live<<L" withContent="<<trace.withContent
                <<L" matchingRoot="<<trace.matched<<L" nativeHr="<<diagnostics::hr(trace.hr)
                <<L" localPeers="<<view.localPeers<<L" width="<<view.client.width<<L" scale="<<view.scale;
            auto box=[&](auto r){info<<L"("<<r.x<<L","<<r.y<<L","<<r.width<<L","<<r.height<<L")";};
            if (view.native.startBox) {info<<L" localStart=";box(*view.native.startBox);}
            for (auto const& a:view.anchors) {
                info<<L" peer=";box(a.screen);info<<L" local=";box(a.local);
            }
            Log(info.str());
        }
        if (!view.identity.bar && !island && view.barCount>1 && probes<4 && now>=nextProbe) {
            RequestNativeProbe(owner);
            nextProbe=now+std::chrono::seconds(2u<<probes++);
        }
        if (!view.identity.bar) {
            if (timer.Interval()!=std::chrono::milliseconds(100)) timer.Interval(std::chrono::milliseconds(100));
            if (state.binding) state.clear();
            auto status=L"Taskbar waiting for physical taskbar identity match="+
                std::wstring(view.identity.method)+L" taskbars="+std::to_wstring(view.barCount)+
                L" centers="+std::to_wstring(view.identity.votes)+L"/"+std::to_wstring(view.anchorCount)+
                L" width="+std::to_wstring(view.client.width)+
                L" island="+std::to_wstring(reinterpret_cast<uintptr_t>(island))+
                L" elimination="+std::to_wstring(frame->allowElimination);
            if (status!=lastStatus) {lastStatus=status;Log(status);}
            return;
        }
        const bool primary=view.primary();
        const bool centered=taskbar::centeredBar();
        bool shown=false;
        auto& desktops=Desktop().items;
        auto entry=desktops.find(view.identity.bar->window);
        if (entry!=desktops.end()) {
            if (state.layer.element()) state.clear();
            auto& surface=*entry->second;
            if (view.precise && view.map && state.prepare(host,view,centered,true)) {
                surface.refine(state,*view.map,centered,host.ActualTheme()==ElementTheme::Light,lease);
            }
            shown=surface.layout.visibleMask!=0;
            state.visibleMask=surface.layout.visibleMask;
            state.first=surface.layout.first;
            state.status=surface.observation.expired()?L"desktop native":L"desktop refined";
        } else {
            shown=state.render(host,view,*frame,centered);
        }
        if (state.samples>=4 && timer.Interval()!=std::chrono::milliseconds(100))
            timer.Interval(std::chrono::milliseconds(100));
        const auto progress=owner->taskbars.progress(lease,shown);
        std::wostringstream line;
        line<<L"Taskbar "<<(primary?L"primary":view.identity.bar?L"secondary":L"local")
            <<L" host="<<element.Name().c_str()<<L" "<<view.client.width<<L"x"<<view.client.height
            <<L" hwnd="<<(view.identity.bar?view.identity.bar->window:0)
            <<L" startHwnd="<<view.identity.bar->startWindow<<L" bridge="<<view.identity.bar->bridge
            <<L" island="<<reinterpret_cast<uintptr_t>(island)<<L" elimination="<<frame->allowElimination
            <<L" match="<<view.identity.method<<L" centers="<<view.identity.votes<<L"/"<<view.anchorCount
            <<L" source="<<view.source<<L" precise="<<view.precise
            <<L" start="<<bool(view.native.start)<<L" task="<<bool(view.native.task)
            <<L" occupied="<<state.space.occupied.size()<<L" gaps="<<state.space.available.size()
            <<L" visible="<<shown<<L" status="<<state.status;
        const auto origin=view.origin();
        line<<L" origin=("<<origin.first<<L","<<origin.second<<L")"
            <<L" firstRegion="<<state.first<<L" taskbars="<<view.barCount<<L" request="<<frame->request;
        for (unsigned i=0;i<state.pending.size() && state.first;++i) {
            auto const& area=state.pending[i];
            auto const& item=frame->at(state.first+i);
            line<<L" region="<<state.first+i<<L" range="<<area.along<<L"+"<<area.length
                <<L" mode="<<(item.empty()?L"empty":item.mode==taskbar_ipc::Mode::mosaic?L"mosaic":L"normal")
                <<L" shown="<<((state.visibleMask>>i)&1);
        }
        auto status=line.str();
        if (status!=lastStatus) {
            lastStatus=status;
            const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
                Clock::now()-owner->taskbars.started).count();
            Log(status+L" bound="+std::to_wstring(progress.bound)+L" displayed="+
                std::to_wstring(progress.shown)+L"/"+std::to_wstring(progress.active)+
                L" runtimeMs="+std::to_wstring(elapsed));
        }
    }
};
struct ThreadTaskbars {
    std::shared_ptr<taskbar::IslandLinks> islands=std::make_shared<taskbar::IslandLinks>();
    std::vector<std::shared_ptr<TaskbarWatch>> watches;
    std::vector<taskbar::Root> roots;
    DispatcherTimer discoveryTimer{nullptr};
    event_token discoveryToken{};
    size_t rootCursor=0;
    DispatcherTimer cold{nullptr};
    event_token coldToken{};
    unsigned round=0;
};
std::shared_ptr<ThreadTaskbars> const& LocalTaskbars() {
    static thread_local auto state=std::make_shared<ThreadTaskbars>();
    return state;
}
Windows::Foundation::IAsyncAction ClearDispatcher(Windows::UI::Core::CoreDispatcher dispatcher) {
    HRESULT cleared=E_PENDING;
    co_await dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal,[&cleared]() {
        auto& state=*LocalTaskbars();
        cleared=S_OK;
        Desktop().reset();
        std::erase_if(state.watches,[&](auto const& watch) {
            try { watch->close(); return true; }
            catch (...) { cleared=to_hresult(); LogException(L"Taskbar teardown"); return false; }
        });
        if (state.discoveryTimer) {
            state.discoveryTimer.Stop();
            if (state.discoveryToken.value) state.discoveryTimer.Tick(state.discoveryToken);
            state.discoveryTimer=nullptr; state.discoveryToken={};
        }
        if (state.cold) {
            state.cold.Stop();
            if (state.coldToken.value) state.cold.Tick(state.coldToken);
            state.cold=nullptr; state.coldToken={}; state.round=0;
        }
        state.roots.clear(); state.rootCursor=0;
        state.islands=std::make_shared<taskbar::IslandLinks>();
    });
    LogHr(L"Taskbar UI cleanup",cleared);
    check_hresult(cleared);
}

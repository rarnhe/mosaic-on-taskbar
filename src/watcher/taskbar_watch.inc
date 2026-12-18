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
#ifdef TASKBAR_DIAGNOS
            auto status=L"Taskbar desktop hwnd="+std::to_wstring(b.window)+
                L" layout="+(surface.observation.expired()?L"native":L"xaml")+
                L" firstRegion="+std::to_wstring(surface.layout.first)+
                L" visibleMask="+std::to_wstring(surface.layout.visibleMask)+
                L" request="+std::to_wstring(frame->request);
            if (surface.last!=status) {surface.last=status;Log(status);}
#endif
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
        start();
    }
    void close() {
        suspended=true;
        if (auto target=anchor.get()) {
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
    DispatcherTimer timer;
    event_token tickToken{}, layoutToken{}, unloadToken{}, loadToken{};
    taskbar::Measurement state;
    std::shared_ptr<int> lease;
    using Clock=std::chrono::steady_clock;
    Clock::time_point retryAfter{};
    bool running=false,suspended=false,changing=false;
    void pause() { timer.Stop(); running=false; }
    void resetLayout() {
        pause();lease.reset();state.clear();taskbar::trays.update(this,{});
        retryAfter={};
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
        auto view=taskbar::measure(host,islands->find(host),&owner->taskbars,lease);
        if (!view.identity.bar || !view.precise || !view.map) {
            lease.reset();
            state.clear();
            return;
        }
        auto& items=Desktop().items;
        auto entry=items.find(view.identity.bar->window);
        const bool centered=taskbar::centeredBar();
        if (entry!=items.end() && state.prepare(host,view,centered)) {
            const auto& m=*view.map;
            entry->second->refine(state.pending,{(m.x-m.client.x)/m.scale,(m.y-m.client.y)/m.scale,0,0},
                                  centered,host.ActualTheme()==ElementTheme::Light,lease);
        }
        if (state.samples>=4 && timer.Interval()!=std::chrono::milliseconds(100))
            timer.Interval(std::chrono::milliseconds(100));
    }
};
struct ThreadTaskbars {
    std::shared_ptr<taskbar::IslandLinks> islands=std::make_shared<taskbar::IslandLinks>();
    std::vector<std::shared_ptr<TaskbarWatch>> watches;
    std::vector<taskbar::Root> roots;
    DispatcherTimer discoveryTimer{nullptr};
    event_token discoveryToken{};
    size_t rootCursor=0;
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
        state.roots.clear(); state.rootCursor=0;
        state.islands=std::make_shared<taskbar::IslandLinks>();
    });
    LogHr(L"Taskbar UI cleanup",cleared);
    check_hresult(cleared);
}

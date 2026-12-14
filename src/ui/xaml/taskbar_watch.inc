class TaskbarWatch : public std::enable_shared_from_this<TaskbarWatch> {
public:
    TaskbarWatch(FrameworkElement const& target,std::shared_ptr<cleanup::Runtime> const& owner)
        : anchor(make_weak(target)), runtime(owner) {}
    weak_ref<FrameworkElement> anchor;

    void listen(FrameworkElement const& target) {
        auto weak=weak_from_this();
        timer.Interval(std::chrono::milliseconds(100));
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
                Log(L"Taskbar button unloaded");
            }} catch (...) { LogException(L"Taskbar button unload"); }
        });
        loadToken=target.Loaded([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) { watch->suspended=false; watch->start(); } }
            catch (...) { LogException(L"Taskbar button load"); }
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
    std::weak_ptr<cleanup::Runtime> runtime;
    bool active() const {
        auto owner=runtime.lock();
        return owner && !owner->stopping();
    }
    DispatcherTimer timer;
    event_token tickToken{}, layoutToken{}, unloadToken{}, loadToken{};
    taskbar::TaskbarState state;
    using Clock=std::chrono::steady_clock;
    Clock::time_point retryAfter{},lastFrame{};
    bool running=false,suspended=false,changing=false;
    std::wstring lastStatus;
    void pause() { timer.Stop(); running=false; }
    void resetLayout() {
        pause();state.clear();taskbar::trays.update(this,{});
        lastFrame={};retryAfter={};lastStatus.clear();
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
            taskbar::trays.update(this,watcher::visible(element)?taskbar::screenRect(element):std::nullopt);
            return;
        }
        auto host=element.try_as<Grid>();
        if (!host || !watcher::visible(host) || !host.XamlRoot()) {state.hide();return;}

        taskbar::Occupancy native;
        taskbar::collect(host,host,native);
        if (!native.complete || !native.start) {state.hide();return;}
        auto map=taskbar::locate(host,native.start,host.XamlRoot().RasterizationScale());
        if (!map) {
            state.hide();
            if (lastStatus!=L"unmapped") {Log(L"Taskbar: waiting for an unambiguous screen anchor");lastStatus=L"unmapped";}
            return;
        }
        if (state.hwnd!=map->hwnd) {state.clear();state.hwnd=map->hwnd;}
        taskbar::addTray(*map,native.boxes);
        auto value=owner->display(map->monitor);
        const double dt=lastFrame==Clock::time_point{}?0:(std::min)(0.25,std::chrono::duration<double>(now-lastFrame).count());
        lastFrame=now;
        const bool shown=state.render(host,map->local(map->client),native,value,dt);
        auto status=std::wstring(L"Taskbar DISPLAY")+std::to_wstring(map->monitor)+
            L" occupied="+std::to_wstring(state.space.occupied.size())+
            L" gaps="+std::to_wstring(state.space.available.size())+
            L" visible="+std::to_wstring(shown);
        if (auto best=state.space.widest()) status+=L" range="+std::to_wstring(best->first)+L".."+std::to_wstring(best->last);
        if (status!=lastStatus) {lastStatus=status;Log(status);}
    }
};
struct ThreadTaskbars {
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
    });
    LogHr(L"Taskbar UI cleanup",cleared);
    check_hresult(cleared);
}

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
        pause();taskbar::session.remove(this);state.clear();taskbar::trays.update(this,{});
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
            taskbar::trays.update(this,watcher::visible(element)?taskbar::projectedRect(element):std::nullopt);
            return;
        }
        auto host=element.try_as<Grid>();
        const auto view=taskbar::measure(host);
        const bool primary=view.primary();
        const bool activeStart=taskbar::session.observe(this,primary,
            view.native.complete && view.native.start,now);
        auto frame=owner->frame();
        const double dt=lastFrame==Clock::time_point{}?0:(std::min)(0.25,std::chrono::duration<double>(now-lastFrame).count());
        lastFrame=now;
        const bool located=primary || view.map.has_value();
        if (!activeStart || !located) {
            state.clear();
            state.status=activeStart?L"waiting for desktop position":L"waiting for primary StartButton";
        }
        const bool shown=activeStart && located && state.render(host,view,std::move(frame.content),dt,frame.epoch);
        std::wostringstream line;
        line<<L"Taskbar "<<(primary?L"primary":view.map?L"secondary":L"local")
            <<L" host="<<element.Name().c_str()<<L" "<<view.client.width<<L"x"<<view.client.height
            <<L" start="<<bool(view.native.start)<<L" task="<<bool(view.native.task)
            <<L" occupied="<<state.space.occupied.size()<<L" gaps="<<state.space.available.size()
            <<L" visible="<<shown<<L" status="<<state.status;
        const auto origin=view.origin();
        line<<L" origin=("<<origin.first<<L","<<origin.second<<L")"
            <<L" totalDip="<<state.plan.length<<L" columns="<<state.plan.columns;
        for (auto const& slice:state.plan.local)
            line<<L" range="<<slice.area.along<<L"+"<<slice.area.length<<L" offset="<<slice.offset<<L" dotOffset="<<state.plan.dotOffset(slice);
        auto status=line.str();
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

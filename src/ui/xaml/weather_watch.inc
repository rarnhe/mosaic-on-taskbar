using WeatherParts=discovery::Parts;
WeatherParts FindWeatherParts(FrameworkElement const& button) { return discovery::parts(button); }
void CountCards(DependencyObject const& node, unsigned depth, unsigned& budget, layout::WeatherSample& sample) {
    if (!budget || depth>24) return;
    --budget;
    if (get_class_name(node)==L"AdaptiveCards.Rendering.Uwp.WholeItemsPanel") {
        ++sample.cards;
        if (auto card=node.try_as<FrameworkElement>(); card && card.Visibility()==Visibility::Visible &&
            layout::validSize(card.ActualWidth(),card.ActualHeight())) ++sample.measuredCards;
        return; // Nested WholeItemsPanels belong to the same card.
    }
    for (int i=0; i<Media::VisualTreeHelper::GetChildrenCount(node) && budget; ++i)
        CountCards(Media::VisualTreeHelper::GetChild(node,i),depth+1,budget,sample);
}
layout::WeatherSample SampleWeather(FrameworkElement const& button, WeatherParts const& parts) {
    if (!parts.grid) return {};
    auto const& g=parts.grid;
    layout::WeatherSample result{button.ActualWidth(),button.ActualHeight(),
        parts.panel.ActualWidth(),parts.panel.ActualHeight(),g.ActualWidth(),g.ActualHeight(),
        g.Children().Size(),g.RowDefinitions().Size(),g.ColumnDefinitions().Size(),0,0};
    unsigned budget=256;
    CountCards(g,0,budget,result);
    if (!budget) return {};
    return result;
}
class WeatherWatch : public std::enable_shared_from_this<WeatherWatch> {
public:
    WeatherWatch(FrameworkElement const& target,std::shared_ptr<cleanup::Runtime> const& owner)
        : button(make_weak(target)), runtime(owner) {}
    weak_ref<FrameworkElement> button;

    void listen(FrameworkElement const& target) {
        auto weak=weak_from_this();
        timer.Interval(std::chrono::milliseconds(50));
        tickToken=timer.Tick([weak](auto const&, auto const&) {
            if (auto watch=weak.lock()) {
                try { watch->tick(); } catch (...) {
                    watch->stability.reset();
                    try { watch->expansion.reset(); } catch (...) { LogException(L"Weather gap overlay cleanup"); }
                    watch->screen.hide();
                    if (auto t=watch->baseline.text()) t.Opacity(0);
                    watch->retryAfter=std::chrono::steady_clock::now()+std::chrono::seconds(1);
                    LogException(L"Weather layout tick");
                }
            }
        });
        layoutToken=target.LayoutUpdated([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) watch->layoutChanged(); }
            catch (...) { LogException(L"Weather layout update"); }
        });
        unloadToken=target.Unloaded([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) {
                watch->suspended=true;
                watch->resetLayout();
                Log(L"Weather button unloaded");
            }} catch (...) { LogException(L"Weather button unload"); }
        });
        loadToken=target.Loaded([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) { watch->suspended=false; watch->start(); } }
            catch (...) { LogException(L"Weather button load"); }
        });
        start();
    }
    void close() {
        suspended=true;
        if (auto target=button.get()) {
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
    weak_ref<Grid> sampledGrid;
    weak_ref<Panel> sampledPanel;
    watcher::GapSensor sensor;
    watcher::GapOverlay expansion;
    std::wstring lastExpansion;
    display::Screen screen;
    native_peer::Attachment baseline;
    std::wstring lastObservation,lastEdgeTrace,lastHostTrace;
    std::chrono::steady_clock::time_point nextSample{},lastFrame{},retryAfter{},nextLeftFailureLog{};
    layout::Stability stability;
    std::optional<bool> lastVisible;
    std::wstring lastDisplayStatus;
    std::optional<weather_ipc::Display> lastContent;
    std::optional<layout::Readiness> lastState;
    bool running=false, installed=false, suspended=false, changing=false;
    struct Change {
        bool& flag;
        explicit Change(bool& changing) : flag(changing) { flag=true; }
        ~Change() { flag=false; }
    };

    void pause() { timer.Stop(); running=false; }
    void resetLayout() {
        pause();
        installed=false;
        stability.reset(); screen.remove(); baseline.remove(); expansion.reset(); sensor.reset(); lastExpansion.clear(); lastContent.reset(); lastObservation.clear();
        sampledGrid={}; sampledPanel={};
        lastState.reset(); lastVisible.reset(); lastDisplayStatus.clear();
        nextSample={}; lastFrame={}; retryAfter={};
    }
    void layoutChanged() {
        if (!active() || suspended || changing) return;
        start(); // Geometry is sampled on the timer, not inside layout callbacks.
    }
    void tick() {
        auto target=button.get();
        if (!active() || !target || suspended) { pause(); expansion.reset(); screen.hide(); if (auto t=baseline.text()) t.Opacity(0); return; }
        if (changing) return;
        const auto now=std::chrono::steady_clock::now();
        if (now<retryAfter) return;
        Change guard(changing);
        auto owner=runtime.lock();
        if (!owner || owner->stopping()) { pause(); expansion.reset(); screen.hide(); if (auto t=baseline.text()) t.Opacity(0); return; }
        auto parts=FindWeatherParts(target);
        if (sampledGrid.get()!=parts.grid || sampledPanel.get()!=parts.panel) {
            if (installed) Log(L"Weather template replaced; waiting for stable layout");
            installed=false; stability.reset(); screen.remove(); baseline.remove(); expansion.reset(); sensor.reset(); lastExpansion.clear(); lastContent.reset(); lastObservation.clear();
            lastState.reset(); lastVisible.reset(); lastDisplayStatus.clear(); nextSample={}; lastFrame={};
            sampledGrid=parts.grid ? make_weak(parts.grid) : weak_ref<Grid>{};
            sampledPanel=parts.panel ? make_weak(parts.panel) : weak_ref<Panel>{};
        }
        if (!installed) {
            if (now<nextSample) return;
            nextSample=now+std::chrono::milliseconds(250);
            auto state=stability.observe(SampleWeather(target,parts));
            if (lastState!=state) {
                lastState=state;
                switch (state) {
                case layout::Readiness::waiting: Log(L"Weather waiting for measured cards"); break;
                case layout::Readiness::measuring: Log(L"Weather measuring stable layout"); break;
                case layout::Readiness::ready: Log(L"Weather layout stable (4 samples)"); break;
                }
            }
            if (state!=layout::Readiness::ready) return;
            DumpWeather(target,L"stable");
            installed=true;
        }
        const double dt=lastFrame.time_since_epoch().count() ?
            (std::min)(0.25,std::chrono::duration<double>(now-lastFrame).count()) : 0;
        lastFrame=now;
        const auto value=owner->display();
        if (!lastContent || *lastContent!=value) { lastContent=value; lastDisplayStatus.clear();lastObservation.clear();lastExpansion.clear(); }
        // Observe before expansion; failures are advisory and restore P1.1.
        try {
            sensor.observe(parts.grid,target,nullptr,parts.panel);
            std::wstring observation=std::wstring(sensor.observationStatus())+
                sensor.sideLabel()+L" gap="+
                std::to_wstring(std::round(sensor.measuredGap()*2)/2)+L" proposedPanelWidth="+
                std::to_wstring(std::round(sensor.requestedWidth()*2)/2);
            if (auto edge=sensor.edgeElement()) observation+=L" edgeClass="+std::wstring(winrt::get_class_name(edge).c_str())+
                L" edgeName="+std::wstring(edge.Name().c_str());
            if (auto trace=sensor.takeTrace();!trace.empty() && trace!=lastEdgeTrace) {
                lastEdgeTrace=trace;Log(L"Weather left geometry: "+trace);
            }
            if (lastObservation!=observation) { lastObservation=observation; Log(L"Weather watcher: "+observation); }
            if (value.empty() || value.mode==weather_ipc::Mode::nativeText) expansion.reset();
        } catch (...) {
            expansion.reset(); sensor.rediscover();
            if (lastObservation!=L"observation failed") {
                lastObservation=L"observation failed"; LogException(L"Weather watcher expansion");
            }
        }
        bool shown=false;
        std::wstring status,detail;
        // Empty state owns no visual peers; keep the watcher and receiver alive.
        if (value.empty()) {
            screen.remove();
            baseline.remove();
            status=L"no display text";
        // Nonempty WST1 uses main's native TextBlock path.
        // No watcher precondition. P1 rich modes use separate native peers.
        } else if (value.mode==weather_ipc::Mode::nativeText) {
            screen.remove();
            if (!baseline.intact(parts.panel,parts.grid)) baseline.install(parts.panel,parts.grid,value.title);
            baseline.update(value.title);
            if (auto t=baseline.text()) {
                const auto placement=native_peer::position(t,parts.panel,parts.grid,target);
                shown=placement==native_peer::Placement::visible;
                status=shown?L"main native TextBlock fits beside content":
                    placement==native_peer::Placement::pending?L"main native TextBlock awaiting layout":
                    L"main native TextBlock insufficient clear space";
            } else status=L"main native TextBlock marker already present";
        } else {
            baseline.remove();
            std::optional<watcher::Region> region;
            try { region=expansion.sample(sensor,parts.grid,target,parts.panel,now); }
            catch (...) { expansion.reset(); LogException(L"Weather shared Grid overlay"); }
            if (auto trace=expansion.takeTrace();!trace.empty() && trace!=lastHostTrace) {
                lastHostTrace=trace;Log(L"Weather left host: "+trace);
            }
            // Rich modes must stay outside the selected weather boundary.
            // Never fall back to a peer inside the outer weather button.
            if (region) {
                shown=screen.draw(*region,parts.grid,value,dt);
                detail=std::wstring(region->sharedOverlay?L" mount=sharedGrid":L" mount=weatherPanel")+
                    sensor.sideLabel()+
                    L" x="+std::to_wstring(region->area.x)+L" width="+std::to_wstring(region->area.width)+L" height="+
                    std::to_wstring(region->area.height)+L" scale="+std::to_wstring(region->scale);
            } else screen.hide();
            status=expansion.status();
            if (region) status+=std::wstring(L"; ")+screen.status();
        }
        std::wstring gapStatus=std::wstring(expansion.status())+L" samples="+std::to_wstring(expansion.samples())+
            L" actualPanelWidth="+std::to_wstring(std::round(parts.panel.ActualWidth()*2)/2);
        if (auto canvas=expansion.element()) {
            auto host=watcher::parent(canvas);
            if (auto e=host.try_as<FrameworkElement>()) gapStatus+=L" host="+std::wstring(e.Name().c_str());
            gapStatus+=L" overlayWidth="+std::to_wstring(canvas.ActualWidth());
        }
        if (lastExpansion!=gapStatus) {lastExpansion=gapStatus;Log(L"Weather gap overlay: "+gapStatus);}
        const bool leftFailure=!shown && !value.empty() && value.mode!=weather_ipc::Mode::nativeText &&
            sensor.gapSide()==layout::GapSide::leftOfWeather;
        const bool heartbeat=leftFailure && now>=nextLeftFailureLog;
        if (heartbeat) {
            nextLeftFailureLog=now+std::chrono::seconds(5);
            Log(L"Weather left failure: "+lastObservation+L"; "+gapStatus);
        }
        if (!leftFailure) nextLeftFailureLog={};
        if (lastVisible!=shown || lastDisplayStatus!=status || heartbeat) {
            lastVisible=shown; lastDisplayStatus=status;
            Log(std::wstring(shown?L"Weather display visible: ":L"Weather display hidden: ")+status+detail+
                L"; visualProof=manual");
        }

    }
};
struct ThreadWeather {
    std::vector<std::shared_ptr<WeatherWatch>> watches;
    std::vector<discovery::Root> roots;
    DispatcherTimer discoveryTimer{nullptr};
    event_token discoveryToken{};
    size_t rootCursor=0;
};
std::shared_ptr<ThreadWeather> const& LocalWeather() {
    static thread_local auto state=std::make_shared<ThreadWeather>();
    return state;
}
Windows::Foundation::IAsyncAction ClearDispatcher(Windows::UI::Core::CoreDispatcher dispatcher) {
    HRESULT cleared=E_PENDING;
    co_await dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal,[&cleared]() {
        auto& state=*LocalWeather();
        cleared=S_OK;
        std::erase_if(state.watches,[&](auto const& watch) {
            try { watch->close(); return true; }
            catch (...) { cleared=to_hresult(); LogException(L"Weather teardown"); return false; }
        });
        if (state.discoveryTimer) {
            state.discoveryTimer.Stop();
            if (state.discoveryToken.value) state.discoveryTimer.Tick(state.discoveryToken);
            state.discoveryTimer=nullptr; state.discoveryToken={};
        }
        state.roots.clear(); state.rootCursor=0;
    });
    LogHr(L"Weather UI cleanup",cleared);
    check_hresult(cleared);
}

void QueueWeather(FrameworkElement const& target,std::shared_ptr<cleanup::Runtime> const& runtime) {
    if (runtime->stopping()) return;
    auto& watches=LocalWeather()->watches;
    std::erase_if(watches, [](auto const& watch) {
        if (watch->button.get()) return false;
        watch->close(); return true;
    });
    for (auto const& watch : watches)
        if (watch->button.get()==target) { watch->start(); return; }
    Log(L"Weather target registered class="+std::wstring(get_class_name(target).c_str())+L" name="+std::wstring(target.Name().c_str()));
    auto watch=std::make_shared<WeatherWatch>(target,runtime);
    watches.push_back(watch);
    try { watch->listen(target); }
    catch (...) { watch->close(); std::erase(watches,watch); throw; }
}
// Run one bounded root scan per dispatcher tick. Initial Add notifications can
// precede the completed template; retry a missed root rather than blacklist it.
void ScanPending(std::shared_ptr<cleanup::Runtime> const& runtime) {
    auto& state=*LocalWeather();
    if (runtime->stopping()) { state.discoveryTimer.Stop(); return; }
    std::erase_if(state.roots,[](auto const& r){return !r.node.get();});
    const auto now=discovery::Retry::Clock::now();
    const auto count=state.roots.size();
    for (size_t i=0;i<count;++i) {
        const auto index=(state.rootCursor+i)%count;
        auto& entry=state.roots[index];
        if (!entry.retry.due(now)) continue;
        state.rootCursor=(index+1)%count;
        auto root=entry.node.get();
        if (!root) continue;
        const auto attempt=entry.retry.attempts+1;
        // Advance before calling into XAML, including exception paths.
        entry.retry.scanned(now,false);
        try {
            auto result=discovery::scan(root);
            Log(L"Weather discovery root class="+std::wstring(get_class_name(root).c_str())+
                L" attempt="+std::to_wstring(attempt)+L" nodes="+std::to_wstring(result.visited)+
                L" named="+std::to_wstring(result.named)+L" targets="+std::to_wstring(result.targets.size())+
                L" truncated="+std::to_wstring(result.truncated));
            for (auto const& target:result.targets) QueueWeather(target,runtime);
            if (!result.targets.empty()) {
                // QueueWeather may re-enter visual callbacks. Find the entry again.
                for (auto& r:state.roots) if (r.node.get()==root) { r.retry.scanned(now,true); break; }
            }
        } catch (...) { LogException(L"Weather discovery root scan"); }
        return;
    }
    if (std::none_of(state.roots.begin(),state.roots.end(),[](auto const& r){
        return r.retry.attempts<discovery::Retry::delays.size();
    })) {
        state.discoveryTimer.Stop();
        Log(L"Weather discovery scan budget complete; awaiting new tree notifications");
    }
}
void QueueRoot(DependencyObject const& root,std::shared_ptr<cleanup::Runtime> const& runtime,bool rearm) {
    if (!root) return;
    auto& state=*LocalWeather();
    std::erase_if(state.roots,[](auto const& r){return !r.node.get();});
    for (auto& r:state.roots) if (r.node.get()==root) {
        if (rearm && r.retry.attempts>=discovery::Retry::delays.size()) {
            r.retry.reset(); state.discoveryTimer.Start();
        }
        return;
    }
    if (state.roots.size()>=128) return;
    state.roots.push_back({make_weak(root),{}});
    if (!state.discoveryTimer) {
        state.discoveryTimer=DispatcherTimer{};
        state.discoveryTimer.Interval(std::chrono::milliseconds(250));
        state.discoveryToken=state.discoveryTimer.Tick([owner=std::weak_ptr(runtime)](auto const&,auto const&) {
            try { if (auto active=owner.lock()) ScanPending(active); }
            catch (...) { LogException(L"Weather discovery timer"); }
        });
    }
    state.discoveryTimer.Start();
}
void ObserveElement(FrameworkElement const& element,bool candidate,bool rootEvent,
                    std::shared_ptr<cleanup::Runtime> const& runtime) {
    if (runtime->stopping()) return;
    auto dispatcher=element.Dispatcher();
    if (!runtime->trackUi(reinterpret_cast<uintptr_t>(get_abi(dispatcher)),LocalWeather(),[dispatcher] { return ClearDispatcher(dispatcher); })) return;
    const bool named=candidate || discovery::candidate(get_class_name(element),element.Name());
    if (named) {
        Log(L"Weather discovery candidate class="+std::wstring(get_class_name(element).c_str())+
            L" name="+std::wstring(element.Name().c_str()));
        if (auto target=discovery::target(element)) QueueWeather(target,runtime);
    }
    // Every observed root is deduplicated on its own dispatcher, not on the
    // callback thread. XamlRoot.Content can expose a wider tree than GetParent.
    QueueRoot(watcher::rootOf(element),runtime,named || rootEvent);
    if (auto xr=element.XamlRoot()) QueueRoot(xr.Content(),runtime,named || rootEvent);
}

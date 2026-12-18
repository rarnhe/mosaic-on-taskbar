void QueueTaskbar(FrameworkElement const& target,std::shared_ptr<bridge::Runtime> const& runtime) {
    if (runtime->stopping()) return;
    auto& watches=LocalTaskbars()->watches;
    std::erase_if(watches, [](auto const& watch) {
        if (watch->anchor.get()) return false;
        watch->close(); return true;
    });
    for (auto const& watch : watches)
        if (watch->anchor.get()==target) { watch->start(); return; }
    Log(L"Taskbar target registered class="+std::wstring(get_class_name(target).c_str())+L" name="+std::wstring(target.Name().c_str()));
    auto watch=std::make_shared<TaskbarWatch>(target,runtime);
    watch->islands=LocalTaskbars()->islands;
    watches.push_back(watch);
    try { watch->listen(target); DumpTaskbar(target,L"host registered"); }
    catch (...) { watch->close(); std::erase(watches,watch); throw; }
}
// Run one bounded root scan per dispatcher tick. Initial Add notifications can
// precede the completed template; retry a missed root rather than blacklist it.
void ScanPending(std::shared_ptr<bridge::Runtime> const& runtime) {
    auto& state=*LocalTaskbars();
    if (runtime->stopping()) { state.discoveryTimer.Stop(); return; }
    std::erase_if(state.roots,[](auto const& r){return !r.node.get();});
    const auto now=taskbar::Retry::Clock::now();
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
            // The diagnostic root may initially point at a placeholder.
            // Re-read Content on each retry, including without another Add.
            auto result=taskbar::scan(root);
            if (!result.host) if (auto element=root.try_as<UIElement>()) {
                auto xr=element.XamlRoot();
                auto content=xr?xr.Content():UIElement{nullptr};
                if (content && content!=root) {
                    auto updated=taskbar::scan(content);
                    if (updated.host) result=std::move(updated);
                }
            }
            Log(L"Taskbar discovery root class="+std::wstring(get_class_name(root).c_str())+
                L" attempt="+std::to_wstring(attempt)+L" nodes="+std::to_wstring(result.visited)+
                L" hosts="+std::to_wstring(result.hosts.size())+L" named="+std::to_wstring(result.named)+L" trays="+std::to_wstring(result.trays.size())+
                L" host="+(result.host?std::wstring(result.host.Name().c_str()):L"<none>")+
                L" truncated="+std::to_wstring(result.truncated));
            for (auto const& tray:result.trays) QueueTaskbar(tray,runtime);
            // A tray may be realized before the task list on the same root.
            if (result.host) {
                for (auto const& grid:result.hosts) QueueTaskbar(grid,runtime);
                // QueueTaskbar may re-enter visual callbacks. Find the entry again.
                for (auto& r:state.roots) if (r.node.get()==root) { r.retry.scanned(now,true); break; }
            }
        } catch (...) { LogException(L"Taskbar discovery root scan"); }
        return;
    }
    if (std::none_of(state.roots.begin(),state.roots.end(),[](auto const& r){
        return r.retry.attempts<taskbar::Retry::delays.size();
    })) {
        state.discoveryTimer.Stop();
        Log(L"Taskbar discovery scan budget complete; awaiting new tree notifications");
    }
}
void QueueRoot(DependencyObject const& root,std::shared_ptr<bridge::Runtime> const& runtime,bool rearm) {
    if (!root) return;
    auto& state=*LocalTaskbars();
    std::erase_if(state.roots,[](auto const& r){return !r.node.get();});
    for (auto& r:state.roots) if (r.node.get()==root) {
        if (rearm && r.retry.attempts) {
            r.retry.reset(); state.discoveryTimer.Start();
        }
        return;
    }
    if (state.roots.size()>=128) {
        if (!rearm) return;
        // Keep discovery bounded even when Explorer creates many other islands.
        state.roots.erase(state.roots.begin());
    }
    state.roots.push_back({make_weak(root),{}});
    if (rearm) state.rootCursor=state.roots.size()-1;
    if (!state.discoveryTimer) {
        state.discoveryTimer=DispatcherTimer{};
        state.discoveryTimer.Interval(std::chrono::milliseconds(50));
        state.discoveryToken=state.discoveryTimer.Tick([owner=std::weak_ptr(runtime)](auto const&,auto const&) {
            try { if (auto active=owner.lock()) ScanPending(active); }
            catch (...) { LogException(L"Taskbar discovery timer"); }
        });
    }
    state.discoveryTimer.Start();
}
void ObserveElement(FrameworkElement const& element,bool candidate,bool rootEvent,
                    std::shared_ptr<bridge::Runtime> const& runtime,Hosting::DesktopWindowXamlSource const& source) {
    if (runtime->stopping()) return;
    auto dispatcher=element.Dispatcher();
    if (!runtime->trackUi(reinterpret_cast<uintptr_t>(get_abi(dispatcher)),LocalTaskbars(),[dispatcher] { return ClearDispatcher(dispatcher); })) return;
    LocalTaskbars()->islands->remember(source);
    const auto type=get_class_name(element);
    const auto name=element.Name();
    const bool named=candidate || taskbar::candidate(type,name);
    if (named) {
        Log(L"Taskbar discovery candidate class="+std::wstring(type.c_str())+L" name="+std::wstring(name.c_str()));
        if (taskbar::trayFrame(type,name)) QueueTaskbar(element,runtime);
        // A dedicated frame scan is independent of the size of the outer tree.
        if (taskbar::frame(type,name)) QueueRoot(element,runtime,true);
    }
    // Decide on a common mount only from a root traversal, never from the
    // nearest Grid during a button's Add notification.
    auto xr=element.XamlRoot();
    auto content=xr?xr.Content():UIElement{nullptr};
    if (rootEvent) {
        QueueRoot(element,runtime,true);
        // The internal visual above a RootScrollViewer may be a plain
        // DependencyObject, with sibling Island trees outside Content.
        try {
            DependencyObject top=element;
            for (unsigned i=0;i<32;++i) {
                auto parent=Media::VisualTreeHelper::GetParent(top);
                if (!parent || parent==top) break;
                top=parent;
            }
            if (top!=element) QueueRoot(top,runtime,true);
        } catch (...) { LogException(L"Taskbar root ancestry"); }
    }
    if (content) QueueRoot(content,runtime,named || rootEvent);
    if (!content || named || rootEvent) QueueRoot(watcher::rootOf(element),runtime,named || rootEvent);
}

// Drive discovery from the native owner even if the initial diagnostics
// snapshot was delivered entirely to another XAML dispatcher.
void ProbeOwner(std::shared_ptr<bridge::Runtime> const& runtime) {
    auto& state=*LocalTaskbars();
    auto& timer=state.cold;
    if (runtime->stopping()) { timer.Stop(); return; }
    const auto round=++state.round;
    const auto missing=runtime->taskbars.missing(GetCurrentThreadId());
    if (missing.empty() && round>2) { timer.Stop(); return; }
    timer.Interval(std::chrono::milliseconds(round<12?80:round<16?200:round<20?1000:5000));
    for (auto const& bar:missing) {
        try {
            HRESULT hr=S_FALSE;
            const bool probe=round==1 || round==5 || round==12;
            auto content=state.islands->contentFor(bar,probe,&hr);
            if (probe || (content && round<=12))
                Log(L"Taskbar reverse hwnd="+std::to_wstring(bar.window)+L" bridge="+
                    std::to_wstring(bar.bridge)+L" nativeModel="+diagnostics::hr(hr)+
                    L" content="+std::to_wstring(bool(content))+L" round="+std::to_wstring(round));
            if (content) {
                auto result=taskbar::scan(content);
                for (auto const& grid:result.hosts) QueueTaskbar(grid,runtime);
                for (auto const& tray:result.trays) QueueTaskbar(tray,runtime);
            }
        } catch (...) { if (round==1) LogException(L"Taskbar bridge lookup"); }
    }
    if (round==1 || round==4 || round==10 || round==15 || round==20) {
        auto window=Windows::UI::Xaml::Window::Current();
        if (window) QueueRoot(window.Content(),runtime,true);
        // Revisit the owning thread's placeholder roots, including siblings
        // outside Window.Content. Don't rearm foreign popup dispatchers.
        const auto roots=state.roots;
        for (auto const& root:roots) if (auto node=root.node.get()) QueueRoot(node,runtime,true);
        if (round==15 && !missing.empty()) {
            auto p=runtime->taskbars.progress();
            Log(L"Taskbar cold pending="+std::to_wstring(missing.size())+
                L" bound="+std::to_wstring(p.bound)+L" displayed="+std::to_wstring(p.shown)+
                L"/"+std::to_wstring(p.active));
        }
    }
}
void StartOwner(std::shared_ptr<bridge::Runtime> const& runtime,IXamlDiagnostics* diagnosticsSite) {
    const auto bars=taskbar::nativeBars();
    if (std::none_of(bars.begin(),bars.end(),[](auto const& bar){
        return bar.thread==GetCurrentThreadId();
    })) return;
    auto& state=*LocalTaskbars();
    if (state.cold) return;
    DependencyObject node{nullptr};
    try {
        com_ptr<::IInspectable> raw;
        const auto hr=diagnosticsSite->GetUiLayer(raw.put());
        LogHr(L"Taskbar owner GetUiLayer",hr);
        if (SUCCEEDED(hr) && raw) {
            auto layer=raw.try_as<DependencyObject>();
            if (layer && layer.Dispatcher() && layer.Dispatcher().HasThreadAccess()) node=layer;
        }
    } catch (...) { LogException(L"Taskbar diagnostics layer"); }
    auto dispatcher=node?node.Dispatcher():Windows::UI::Core::CoreDispatcher{nullptr};
    if (!dispatcher) {
        auto core=Windows::UI::Core::CoreWindow::GetForCurrentThread();
        if (core) dispatcher=core.Dispatcher();
    }
    if (!dispatcher) {
        auto window=Windows::UI::Xaml::Window::Current();
        if (window) dispatcher=window.Dispatcher();
    }
    if (!dispatcher || !dispatcher.HasThreadAccess()) {
        Log(L"Taskbar native owner has no CoreDispatcher");
        return;
    }
    if (!runtime->trackUi(reinterpret_cast<uintptr_t>(get_abi(dispatcher)),LocalTaskbars(),
        [dispatcher]{return ClearDispatcher(dispatcher);})) return;
    Desktop().start(runtime);
    state.cold=DispatcherTimer{};
    state.cold.Interval(std::chrono::milliseconds(16));
    state.coldToken=state.cold.Tick([owner=std::weak_ptr(runtime)](auto const& sender,auto const&) {
        try {
            if (auto active=owner.lock()) ProbeOwner(active);
            else sender.template as<DispatcherTimer>().Stop();
        } catch (...) { LogException(L"Taskbar owner scan"); }
    });
    state.cold.Start();
    Log(L"Taskbar native owner discovery started");
    if (node) {
        if (auto element=node.try_as<FrameworkElement>())
            ObserveElement(element,false,true,runtime,nullptr);
        else QueueRoot(node,runtime,true);
    }
}

struct Watcher:implements<Watcher,IVisualTreeServiceCallback,non_agile>{
    com_ptr<IXamlDiagnostics> diag;
    std::weak_ptr<bridge::Runtime> owner;
    // A later Add may be the first child of a previously empty source.
    std::mutex sourceMutex;
    std::set<decltype(VisualElement::Handle)> sourceHandles;
    Watcher(com_ptr<IXamlDiagnostics> d,std::shared_ptr<bridge::Runtime> const& runtime)
        :diag(std::move(d)),owner(runtime){}
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation,VisualElement e,VisualMutationType mutation) noexcept override{
        auto runtime=owner.lock();
        if (!runtime || runtime->stopping()) return S_OK;
        try {
            bool sourceParent=false;
            {
                std::lock_guard lock(sourceMutex);
                if (mutation!=Add) {
                    sourceHandles.erase(e.Handle);
                    return S_OK;
                }
                sourceParent=sourceHandles.contains(relation.Parent);
            }
            std::wstring_view type=e.Type ? e.Type : L"";
            std::wstring_view name=e.Name ? e.Name : L"";
            const bool candidate=taskbar::candidate(type,name);
            const bool rootEvent=relation.Parent==0;
            if (rootEvent || type.ends_with(L"DesktopWindowXamlSource"))
                Log(L"Taskbar diagnostic root type="+std::wstring(type)+
                    L" handle="+std::to_wstring(e.Handle)+L" parent="+std::to_wstring(relation.Parent));
            com_ptr<::IInspectable> raw;
            auto hr=diag->GetIInspectableFromHandle(e.Handle,raw.put());
            if (FAILED(hr)) { LogHr(L"GetIInspectableFromHandle",hr); return S_OK; }
            Windows::Foundation::IInspectable obj{nullptr};
            copy_from_abi(obj,raw.get());
            auto element=obj.try_as<FrameworkElement>();
            Hosting::DesktopWindowXamlSource source{nullptr};
            if (!element) {
                source=obj.try_as<Hosting::DesktopWindowXamlSource>();
                if (source) {
                    {
                        std::lock_guard lock(sourceMutex);
                        sourceHandles.insert(e.Handle);
                    }
#ifdef TASKBAR_DIAGNOS
                    HRESULT nativeHr{};
                    const auto child=taskbar::islandWindow(source,&nativeHr);
                    Log(L"Taskbar diagnostic source handle="+std::to_wstring(e.Handle)+
                        L" island="+std::to_wstring(reinterpret_cast<uintptr_t>(child))+
                        L" hr="+diagnostics::hr(nativeHr));
#endif
                    auto content=source.Content();
                    if (content) element=content.try_as<FrameworkElement>();
                    if (!element) {
                        LocalTaskbars()->islands->remember(source);
                        return S_OK;
                    }
                }
            }
            if (!element) {
                // PopupRoot, media roots and other internal roots need not
                // implement FrameworkElement. Retain the actual visual root.
                if (rootEvent) if (auto node=obj.try_as<DependencyObject>()) {
                    auto dispatcher=node.Dispatcher();
                    if (dispatcher && dispatcher.HasThreadAccess() &&
                        runtime->trackUi(reinterpret_cast<uintptr_t>(get_abi(dispatcher)),
                            LocalTaskbars(),[dispatcher]{return ClearDispatcher(dispatcher);}))
                        QueueRoot(node,runtime,true);
                }
                return S_OK;
            }
            if (!source && relation.Parent && (sourceParent || taskbar::frame(type,name))) {
                com_ptr<::IInspectable> parent;
                if (SUCCEEDED(diag->GetIInspectableFromHandle(relation.Parent,parent.put())) && parent) {
                    Windows::Foundation::IInspectable candidateSource{nullptr};
                    copy_from_abi(candidateSource,parent.get());
                    source=candidateSource.try_as<Hosting::DesktopWindowXamlSource>();
                }
            }
            auto dispatcher=element.Dispatcher();
            if (dispatcher.HasThreadAccess()) {
                ObserveElement(element,candidate,rootEvent,runtime,source);
            } else {
                dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal,
                    [weak=make_weak(element),owner=owner,candidate,rootEvent,source=source?make_weak(source):weak_ref<Hosting::DesktopWindowXamlSource>{}] {
                        try {
                            if (auto active=owner.lock(); active && !active->stopping())
                                if (auto target=weak.get()) ObserveElement(target,candidate,rootEvent,active,source.get());
                        } catch (...) { LogException(L"Observe dispatched layout"); }
                    });
            }
        } catch (...) { LogException(L"OnVisualTreeChange"); }
        return S_OK;
    }
};
struct Binding {
    std::mutex mutex;
    com_ptr<IUnknown> site;
    com_ptr<IVisualTreeService> service;
    com_ptr<Watcher> watcher;
    bool advised=false;

    HRESULT detach() {
        std::lock_guard lock(mutex);
        if (advised) {
            auto result=service->UnadviseVisualTreeChange(watcher.get());
            LogHr(L"UnadviseVisualTreeChange",result);
            if (FAILED(result)) return result;
        }
        advised=false; watcher=nullptr; service=nullptr; site=nullptr;
        return S_OK;
    }
};
struct Tap:implements<Tap,IObjectWithSite,non_agile>{
    std::shared_ptr<Binding> binding;
    std::shared_ptr<bridge::Runtime> runtime;
    HRESULT release(bool closeWhenEmpty) {
        if (!binding) return S_OK;
        auto hr=binding->detach();
        if (FAILED(hr)) return hr;
        if (runtime) runtime->forget(reinterpret_cast<uintptr_t>(binding.get()),closeWhenEmpty);
        binding.reset(); runtime.reset();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* value) noexcept override{
        Log(value?L"SetSite(non-null)":L"SetSite(null)");
        try{
            check_hresult(release(!value));
            if (!value) { LogHr(L"SetSite",S_OK); return S_OK; }
            binding=std::make_shared<Binding>();
            binding->site.copy_from(value);
            auto d=binding->site.as<IXamlDiagnostics>();
            binding->service=binding->site.as<IVisualTreeService>();
            HMODULE pinned{};
            check_bool(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&QueueTaskbar),&pinned));
            {
                std::lock_guard lock(binding->mutex);
                runtime=bridge::Runtime::subscribe(reinterpret_cast<uintptr_t>(binding.get()));
                Log(L"MosaicTaskbar message receiver ready");
                binding->watcher=make_self<Watcher>(d,runtime);
                auto result=binding->service->AdviseVisualTreeChange(binding->watcher.get());
                LogHr(L"AdviseVisualTreeChange",result);
                check_hresult(result);
                binding->advised=true;
            }
            try { StartOwner(runtime,d.get()); }
            catch (...) { LogException(L"Taskbar native owner discovery"); }
            // Seed cold discovery even when initial diagnostics contains only
            // overlay roots. Window.Current can be absent for desktop islands.
            try {
                auto window=Windows::UI::Xaml::Window::Current();
                if (window && window.Dispatcher().HasThreadAccess()) {
                    auto content=window.Content();
                    if (content) if (auto element=content.try_as<FrameworkElement>())
                        ObserveElement(element,false,true,runtime,nullptr);
                }
            } catch (...) { LogException(L"Taskbar initial Window content"); }
            RequestNativeProbe(runtime,true);
            LogHr(L"SetSite",S_OK); return S_OK;
        } catch (...) {
            auto result=to_hresult();
            LogException(L"SetSite");
            release(true);
            return result;
        }
    }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID iid,void** out) noexcept override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if (!binding) return E_FAIL;
        std::lock_guard lock(binding->mutex);
        return binding->site ? binding->site->QueryInterface(iid,out) : E_FAIL;
    }
};
struct Factory:implements<Factory,IClassFactory>{
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID iid,void** out) noexcept override{
        if(!out)return E_POINTER;*out=nullptr;
        if(outer)return CLASS_E_NOAGGREGATION;
        try{auto result=make_self<Tap>()->QueryInterface(iid,out);LogHr(L"CreateInstance",result);return result;}catch(...){auto result=to_hresult();LogException(L"CreateInstance");return result;}
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) noexcept override{return S_OK;}
};
}
STDAPI DllGetClassObject(REFCLSID cls,REFIID iid,void** out){
    if(!out)return E_POINTER;*out=nullptr;
    Log(L"DLL active: DllGetClassObject");
    if(!IsEqualCLSID(cls,TapId))return CLASS_E_CLASSNOTAVAILABLE;
    try{auto result=make_self<Factory>()->QueryInterface(iid,out);LogHr(L"DllGetClassObject",result);return result;}catch(...){auto result=to_hresult();LogException(L"DllGetClassObject");return result;}
}
STDAPI DllCanUnloadNow(){return S_FALSE;}

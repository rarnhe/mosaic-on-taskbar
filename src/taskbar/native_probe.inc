// Only native handles and physical rectangles leave this MTA worker.
// Never make UI Automation client calls from the Explorer UI or IPC pump.
#ifdef TASKBAR_DIAGNOS
void DescribeNative(HWND hwnd) {
    wchar_t cls[128]{};
    RECT rect{};
    DWORD pid{};
    const auto tid=GetWindowThreadProcessId(hwnd,&pid);
    if (pid!=GetCurrentProcessId() || !GetClassNameW(hwnd,cls,128) || !GetWindowRect(hwnd,&rect)) return;
    std::wostringstream line;
    line<<L"Taskbar native hwnd="<<reinterpret_cast<uintptr_t>(hwnd)
        <<L" parent="<<reinterpret_cast<uintptr_t>(GetAncestor(hwnd,GA_PARENT))
        <<L" class="<<cls<<L" thread="<<tid<<L" rect=("<<rect.left<<L","<<rect.top
        <<L","<<rect.right<<L","<<rect.bottom<<L")";
    Log(line.str());
}
BOOL CALLBACK DescribeChild(HWND child,LPARAM data) noexcept {
    auto& left=*reinterpret_cast<unsigned*>(data);
    try { DescribeNative(child); } catch (...) {}
    return --left!=0;
}
#endif
void ProbeNative(bridge::Runtime& runtime,bool dump) {
    auto bars=taskbar::nativeBars();
#ifdef TASKBAR_DIAGNOS
    if (dump) for (auto const& b:bars) {
        auto hwnd=reinterpret_cast<HWND>(b.window);
        DescribeNative(hwnd);
        unsigned left=64;
        EnumChildWindows(hwnd,DescribeChild,reinterpret_cast<LPARAM>(&left));
    }
#endif
    if (bars.empty() || runtime.stopping()) return;
    com_ptr<IUIAutomation> client;
    check_hresult(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,
        __uuidof(IUIAutomation),client.put_void()));
    com_ptr<IUIAutomationCondition> condition;
    VARIANT id{};
    id.vt=VT_BSTR;
    id.bstrVal=SysAllocString(L"StartButton");
    if (!id.bstrVal) throw std::bad_alloc{};
    auto hr=client->CreatePropertyCondition(UIA_AutomationIdPropertyId,id,condition.put());
    VariantClear(&id);
    check_hresult(hr);
    std::map<uintptr_t,std::vector<layout::Box>> obstacles;
    com_ptr<IUIAutomationCondition> buttons;
    VARIANT kind{};
    kind.vt=VT_I4;
    kind.lVal=UIA_ButtonControlTypeId;
    client->CreatePropertyCondition(UIA_ControlTypePropertyId,kind,buttons.put());
    std::vector<taskbar::NativeStart> starts;
    for (auto const& b:bars) {
        if (!b.active || runtime.stopping()) continue;
        com_ptr<IUIAutomationElement> root,button;
        RECT r{};
        hr=client->ElementFromHandle(reinterpret_cast<UIA_HWND>(b.window),root.put());
        if (SUCCEEDED(hr) && root)
            hr=root->FindFirst(TreeScope_Descendants,condition.get(),button.put());
        if (SUCCEEDED(hr) && button) hr=button->get_CurrentBoundingRectangle(&r);
        auto box=taskbar::pixels(r);
        if (SUCCEEDED(hr) && taskbar::centerInside(box,b.client)) starts.push_back({b,box});
        // The legacy task list can omit pinned buttons, search and widgets.
        com_ptr<IUIAutomationElementArray> elements;
        int count=0;
        if (root && buttons && SUCCEEDED(root->FindAll(TreeScope_Descendants,buttons.get(),elements.put())) &&
            elements && SUCCEEDED(elements->get_Length(&count))) {
            for (int i=0;i<count && i<96 && !runtime.stopping();++i) {
                com_ptr<IUIAutomationElement> item;
                RECT bounds{};
                if (FAILED(elements->GetElement(i,item.put())) || !item ||
                    FAILED(item->get_CurrentBoundingRectangle(&bounds))) continue;
                auto rect=taskbar::pixels(bounds);
                if (taskbar::centerInside(rect,b.client) && !taskbar::sameRect(rect,b.client,2))
                    obstacles[b.window].push_back(rect);
            }
        }
#ifdef TASKBAR_DIAGNOS
        std::wostringstream line;
        line<<L"Taskbar native Start hwnd="<<b.window<<L" hr="<<diagnostics::hr(hr)
            <<L" found="<<bool(button)<<L" rect=("<<r.left<<L","<<r.top<<L","<<r.right<<L","<<r.bottom<<L")";
        Log(line.str());
#endif
    }
    runtime.taskbars.publishStarts(std::move(starts),std::move(obstacles));
}
void RequestNativeProbe(std::shared_ptr<bridge::Runtime> const& runtime,bool dump=false) noexcept {
    static std::atomic_bool busy=false;
    static std::atomic<ULONGLONG> next=0;
    if ((!dump && GetTickCount64()<next.load()) || busy.exchange(true)) return;
    try {
        std::thread([runtime,dump] {
            try {
                init_apartment(apartment_type::multi_threaded);
                try { ProbeNative(*runtime,dump); }
                catch (...) { LogException(L"Taskbar native probe"); }
                uninit_apartment();
            } catch (...) { LogException(L"Taskbar probe apartment"); }
            next=GetTickCount64()+1200;
            busy=false;
        }).detach();
    } catch (...) { busy=false;LogException(L"Taskbar probe launch"); }
}

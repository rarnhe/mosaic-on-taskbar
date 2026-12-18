#pragma once
#include <windows.h>
#include "lifecycle.h"

namespace taskbar {
inline layout::Box pixels(RECT r) {
    return {double(r.left),double(r.top),double(r.right-r.left),double(r.bottom-r.top)};
}
inline void readTaskbarChildren(HWND hwnd,Bar& bar) {
    auto child=[&](const wchar_t* cls,layout::Box& box) -> uintptr_t {
        auto h=FindWindowExW(hwnd,nullptr,cls,nullptr);
        RECT r{};
        DWORD pid{};
        if (!h || !GetWindowThreadProcessId(h,&pid) || pid!=GetCurrentProcessId() ||
            GetAncestor(h,GA_ROOT)!=hwnd || !GetWindowRect(h,&r)) return 0;
        box=pixels(r);
        return centerInside(box,bar.client)?reinterpret_cast<uintptr_t>(h):0;
    };
    bar.startWindow=child(L"Start",bar.startRect);
    layout::Box bridge{};
    auto handle=child(L"Windows.UI.Composition.DesktopWindowContentBridge",bridge);
    bar.bridge=sameRect(bridge,bar.client,2)?handle:0;
}
inline std::vector<Bar> nativeBars() {
    std::vector<Bar> bars;
    std::vector<layout::Box> monitors;
    std::vector<size_t> visible;
    for (auto cls:{L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd"}) {
        const bool primary=std::wstring_view(cls)==L"Shell_TrayWnd";
        HWND hwnd=nullptr;
        while ((hwnd=FindWindowExW(nullptr,hwnd,cls,nullptr))) {
            DWORD pid{};
            const auto tid=GetWindowThreadProcessId(hwnd,&pid);
            RECT r{};POINT origin{};
            if (pid!=GetCurrentProcessId()) continue;
            auto& bar=bars.emplace_back();
            bar.window=reinterpret_cast<uintptr_t>(hwnd);
            bar.thread=tid;
            bar.primary=primary;
            bar.active=false;
            if (!IsWindowVisible(hwnd) ||
                !GetClientRect(hwnd,&r) || !ClientToScreen(hwnd,&origin)) continue;
            OffsetRect(&r,origin.x,origin.y);
            auto client=pixels(r);
            if (!layout::validSize(client.width,client.height)) continue;
            auto monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONULL);
            MONITORINFO info{};info.cbSize=sizeof(info);
            if (!monitor || !GetMonitorInfoW(monitor,&info)) continue;
            monitors.push_back(pixels(info.rcMonitor));
            visible.push_back(bars.size()-1);
            bar.monitor=reinterpret_cast<uintptr_t>(monitor);
            bar.client=client;
            bar.active=true;
            readTaskbarChildren(hwnd,bar);
        }
    }
    auto order=readingOrder(monitors);
    for (unsigned i=0;i<order.size();++i) bars[visible[order[i]]].index=i;
    return bars;
}
}

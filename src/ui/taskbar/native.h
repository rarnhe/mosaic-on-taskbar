#pragma once
#include <windows.h>
#include "lifecycle.h"

namespace taskbar {
inline layout::Box pixels(RECT r) {
    return {double(r.left),double(r.top),double(r.right-r.left),double(r.bottom-r.top)};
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
        }
    }
    auto order=readingOrder(monitors);
    for (unsigned i=0;i<order.size();++i) bars[visible[order[i]]].index=i;
    return bars;
}
}

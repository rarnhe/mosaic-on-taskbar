#pragma once
#include <windows.h>
#include "lifecycle.h"

namespace taskbar {
inline layout::Box pixels(RECT r) {
    return {double(r.left),double(r.top),double(r.right-r.left),double(r.bottom-r.top)};
}
inline HWND window(Bar const& b) {return reinterpret_cast<HWND>(b.window);}
inline bool validOwner(Bar const& b) {
    DWORD pid{};
    auto thread=GetWindowThreadProcessId(window(b),&pid);
    return thread && thread==b.thread && pid==b.process && GetAncestor(window(b),GA_ROOT)==window(b);
}
inline std::optional<Bar> readBar(HWND hwnd,DWORD owner,bool primary) {
    Bar b;
    DWORD pid{};
    b.thread=GetWindowThreadProcessId(hwnd,&pid);
    if (!b.thread || pid!=owner || !IsWindowVisible(hwnd)) return {};
    b.process=pid;
    b.window=reinterpret_cast<uintptr_t>(hwnd);
    b.primary=primary;
    RECT r{};POINT origin{};
    if (!GetClientRect(hwnd,&r) || !ClientToScreen(hwnd,&origin)) return {};
    OffsetRect(&r,origin.x,origin.y);
    b.client=pixels(r);
    if (!layout::validSize(b.client.width,b.client.height)) return {};
    b.monitor=reinterpret_cast<uintptr_t>(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST));
    if (!b.monitor) return {};
    auto child=[&](const wchar_t* cls,layout::Box& box) -> uintptr_t {
        auto h=FindWindowExW(hwnd,nullptr,cls,nullptr);
        DWORD childPid{};
        if (!h || !GetWindowThreadProcessId(h,&childPid) || childPid!=pid ||
            GetParent(h)!=hwnd || !GetWindowRect(h,&r) || !centerInside(pixels(r),b.client)) return 0;
        box=pixels(r);
        return reinterpret_cast<uintptr_t>(h);
    };
    b.startWindow=child(L"Start",b.startRect);
    layout::Box bridge{};
    b.bridge=child(L"Windows.UI.Composition.DesktopWindowContentBridge",bridge);
    return b;
}
inline std::vector<Bar> nativeBars() {
    std::vector<Bar> bars;
    std::vector<layout::Box> monitors;
    // A class name alone is not proof of shell ownership.
    DWORD shell{};
    if (!GetWindowThreadProcessId(GetShellWindow(),&shell) || !shell) return {};
    for (auto cls:{L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd"}) {
        const bool primary=std::wstring_view(cls)==L"Shell_TrayWnd";
        HWND hwnd=nullptr;
        while ((hwnd=FindWindowExW(nullptr,hwnd,cls,nullptr))) {
            auto b=readBar(hwnd,shell,primary);
            if (!b) continue;
            MONITORINFO info{};info.cbSize=sizeof(info);
            if (!GetMonitorInfoW(reinterpret_cast<HMONITOR>(b->monitor),&info)) continue;
            monitors.push_back(pixels(info.rcMonitor));
            b->concealed=concealedEdge(b->client,monitors.back());
            bars.push_back(*b);
        }
    }
    auto order=readingOrder(monitors);
    for (unsigned i=0;i<order.size();++i) bars[order[i]].index=i;
    return bars;
}
inline Controls nativeControls(Bar const& b) {
    Controls controls;
    struct Context {Bar const& bar;Controls& result;} context{b,controls};
    EnumChildWindows(window(b),[](HWND h,LPARAM data)->BOOL {
        auto& c=*reinterpret_cast<Context*>(data);
        wchar_t cls[96]{};
        RECT r{};
        DWORD pid{};
        if (!GetWindowThreadProcessId(h,&pid) || pid!=c.bar.process ||
            !GetClassNameW(h,cls,96) || !IsWindowVisible(h) || !GetWindowRect(h,&r) ||
            !centerInside(pixels(r),c.bar.client)) return TRUE;
        std::wstring_view name(cls);
        if (name==L"MSTaskListWClass") c.result.list=pixels(r);
        if (name==L"TrayNotifyWnd" || name==L"ClockButton" || name==L"TrayClockWClass" ||
            name==L"TrayDummySearchControl" || name==L"TrayShowDesktopButtonWClass") {
            try { c.result.occupied.push_back(pixels(r)); }
            catch (...) { return FALSE; }
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&context));
    return controls;
}
}

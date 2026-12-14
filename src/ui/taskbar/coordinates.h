#pragma once
#include "tree.h"
#undef GetClassName
#include <winrt/Windows.UI.Xaml.Automation.Peers.h>
#include <mutex>
#include <map>

namespace taskbar {
inline std::optional<layout::Box> screenRect(FrameworkElement const& element) {
    try {
        using Peer=Automation::Peers::FrameworkElementAutomationPeer;
        auto peer=Peer::FromElement(element);
        if (!peer) peer=Peer::CreatePeerForElement(element);
        if (peer) {
            auto r=peer.GetBoundingRectangle();
            if (layout::validSize(r.Width,r.Height)) return layout::Box{r.X,r.Y,r.Width,r.Height};
        }
    } catch (winrt::hresult_error const&) {}
    return {};
}
// A tray Grid often has no automation peer. Use the first measurable
// descendant as an anchor and project the whole tray through its XAML root.
inline std::optional<layout::Box> trayRect(FrameworkElement const& tray) {
    if (auto direct=screenRect(tray)) return direct;
    auto xr=tray.XamlRoot();
    if (!xr || !layout::validSize(tray.ActualWidth(),tray.ActualHeight())) return {};
    const auto scale=xr.RasterizationScale();
    std::optional<layout::Box> result;
    unsigned budget=256;
    auto visit=[&](auto&& self,DependencyObject const& node,unsigned depth)->void {
        if (result || depth>24 || !budget) return;
        --budget;
        if (auto e=node.try_as<FrameworkElement>()) {
            if (e.Visibility()!=Visibility::Visible) return;
            if (e!=tray) if (auto screen=screenRect(e)) {
                auto local=watcher::bounds(e,tray);
                if (std::abs(local.width*scale-screen->width)<=2 &&
                    std::abs(local.height*scale-screen->height)<=2) {
                    result=layout::Box{screen->x-scale*local.x,screen->y-scale*local.y,
                        scale*tray.ActualWidth(),scale*tray.ActualHeight()};
                    return;
                }
            }
        }
        watcher::children(node,[&](auto const& child){self(self,child,depth+1);});
    };
    visit(visit,tray,0);
    return result;
}
inline layout::Box pixels(RECT r) {
    return {double(r.left),double(r.top),double(r.right-r.left),double(r.bottom-r.top)};
}
struct Mapping {
    HWND hwnd{};
    layout::Box client{};
    double x=0,y=0,scale=1;
    unsigned monitor=0;
    layout::Box local(layout::Box rect) const {return fromScreen(rect,x,y,scale);}
};
inline unsigned displayNumber(HWND window) {
    MONITORINFOEXW info{};info.cbSize=sizeof(info);
    if (!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONULL),&info)) return 0;
    std::wstring_view device(info.szDevice);
    auto i=device.find_last_not_of(L"0123456789");
    return i==device.npos?0:static_cast<unsigned>(wcstoul(info.szDevice+i+1,nullptr,10));
}
// Anchor the local XAML coordinate system to the Start button's physical
// automation bounds. Never infer the monitor from the primary screen origin.
inline std::optional<Mapping> locate(Grid const& host,FrameworkElement const& start,double scale) {
    auto anchor=screenRect(start);
    auto local=watcher::bounds(start,host);
    std::optional<Mapping> match;
    for (auto cls:{L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd"}) {
        HWND hwnd=nullptr;
        while ((hwnd=FindWindowExW(nullptr,hwnd,cls,nullptr))) {
            DWORD pid{};
            auto tid=GetWindowThreadProcessId(hwnd,&pid);
            RECT r{};POINT origin{};
            if (pid!=GetCurrentProcessId() || !IsWindowVisible(hwnd) ||
                !GetClientRect(hwnd,&r) || !ClientToScreen(hwnd,&origin)) continue;
            OffsetRect(&r,origin.x,origin.y);
            auto client=pixels(r);
            Mapping m{hwnd,client,client.x,client.y,scale,displayNumber(hwnd)};
            if (anchor) {
                if (!layout::intersect(client,*anchor)) continue;
                m.x=anchor->x-local.x*scale; m.y=anchor->y-local.y*scale;
            } else {
                // Without an anchor only a unique full-client match is safe.
                if (tid!=GetCurrentThreadId() || std::abs(client.width-host.ActualWidth()*scale)>1 ||
                    std::abs(client.height-host.ActualHeight()*scale)>1) continue;
            }
            if (match) return {};
            match=m;
        }
    }
    return match;
}
// Separate XAML dispatchers share physical rectangles only. Never dereference
// another dispatcher's XAML object. Drop observations after unload or timeout.
struct TrayRegistry {
    using Clock=std::chrono::steady_clock;
    struct Entry { layout::Box box;Clock::time_point time; };
    std::mutex mutex;
    std::map<void*,Entry> entries;
    void update(void* key,std::optional<layout::Box> box) {
        std::lock_guard guard(mutex);
        if (box) entries[key]={*box,Clock::now()}; else entries.erase(key);
    }
    void project(Mapping const& m,std::vector<layout::Box>& boxes) {
        std::lock_guard guard(mutex);
        auto now=Clock::now();
        std::erase_if(entries,[&](auto const& pair){return now-pair.second.time>std::chrono::seconds(1);});
        for (auto const& [key,e]:entries) {
            if (auto cut=layout::intersect(m.client,e.box)) {
                if (cut->width>=m.client.width-1 && cut->height>=m.client.height-1) continue;
                boxes.push_back(m.local(*cut));
            }
        }
    }
};
inline TrayRegistry trays;
inline void addTray(Mapping const& m,std::vector<layout::Box>& boxes) {
    trays.project(m,boxes);
    // The native tray window also covers islands without an automation peer.
    for (auto cls:{L"TrayNotifyWnd",L"ClockButton",L"TrayShowDesktopButtonWClass"}) {
        HWND child=nullptr;
        while ((child=FindWindowExW(m.hwnd,child,cls,nullptr))) {
            RECT r{};
            if (IsWindowVisible(child) && GetWindowRect(child,&r)) boxes.push_back(m.local(pixels(r)));
        }
    }
}
}

#pragma once
#include "tree.h"
#include "region.h"
#include "../../interface/transport.h"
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
// A taskbar/tray Grid often has no automation peer. Use a measurable
// native descendant as an anchor and project through its own XAML root.
inline std::optional<layout::Box> projectedRect(FrameworkElement const& root) {
    if (auto direct=screenRect(root)) return direct;
    auto xr=root.XamlRoot();
    if (!xr || !layout::validSize(root.ActualWidth(),root.ActualHeight())) return {};
    const auto scale=xr.RasterizationScale();
    std::optional<layout::Box> result;
    unsigned budget=256;
    auto visit=[&](auto&& self,DependencyObject const& node,unsigned depth)->void {
        if (result || depth>24 || !budget) return;
        --budget;
        if (auto e=node.try_as<FrameworkElement>()) {
            if (e.Visibility()!=Visibility::Visible) return;
            if (e!=root) if (auto screen=screenRect(e)) {
                auto local=watcher::bounds(e,root);
                if (std::abs(local.width*scale-screen->width)<=2 &&
                    std::abs(local.height*scale-screen->height)<=2) {
                    result=layout::Box{screen->x-scale*local.x,screen->y-scale*local.y,
                        scale*root.ActualWidth(),scale*root.ActualHeight()};
                    return;
                }
            }
        }
        watcher::children(node,[&](auto const& child){self(self,child,depth+1);});
    };
    visit(visit,root,0);
    return result;
}
inline layout::Box pixels(RECT r) {
    return {double(r.left),double(r.top),double(r.right-r.left),double(r.bottom-r.top)};
}
struct Mapping {
    HWND hwnd{};
    layout::Box client{};
    double x=0,y=0,scale=1;
    bool primary=false;
    unsigned index=0;
    layout::Box local(layout::Box rect) const {return fromScreen(rect,x,y,scale);}
};
struct NativeBar {
    Mapping map;
    DWORD thread;
};
inline std::vector<NativeBar> nativeBars(double scale) {
    std::vector<NativeBar> bars;
    std::vector<layout::Box> monitors;
    const auto primary=FindWindowW(L"Shell_TrayWnd",nullptr);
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
            if (!layout::validSize(client.width,client.height)) continue;
            MONITORINFO info{};info.cbSize=sizeof(info);
            if (!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONULL),&info)) continue;
            monitors.push_back(pixels(info.rcMonitor));
            bars.push_back({{hwnd,client,client.x,client.y,scale,hwnd==primary},tid});
        }
    }
    auto order=readingOrder(monitors);
    for (unsigned i=0;i<order.size();++i) bars[order[i]].map.index=i;
    return bars;
}
inline bool fullClient(Grid const& host,Mapping const& m) {
    return std::abs(m.client.width-host.ActualWidth()*m.scale)<=1 &&
           std::abs(m.client.height-host.ActualHeight()*m.scale)<=1;
}
// Prefer physical anchors. Dimensions alone cannot distinguish equal bars.
inline std::optional<Mapping> locate(Grid const& host,FrameworkElement const& item,double scale,
                                     std::vector<NativeBar> const& bars) {
    auto anchor=item==host?projectedRect(host):screenRect(item);
    if (!anchor) return {};
    auto local=watcher::bounds(item,host);
    if (std::abs(anchor->width-local.width*scale)>2 ||
        std::abs(anchor->height-local.height*scale)>2) return {};
    std::optional<Mapping> match;
    for (auto const& bar:bars) {
        auto m=bar.map;
        if (!layout::intersect(m.client,*anchor)) continue;
        if (match) return {};
        m.x=anchor->x-local.x*scale;m.y=anchor->y-local.y*scale;
        match=m;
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
                if (m.client.height>m.client.width ? cut->height>=m.client.height-1 :
                                                     cut->width>=m.client.width-1) continue;
                boxes.push_back(m.local(*cut));
            }
        }
    }
};
inline TrayRegistry trays;
inline void addTray(Mapping const& m,std::vector<layout::Box>& boxes) {
    trays.project(m,boxes);
    if (!m.hwnd) return;
    // The native tray window also covers islands without an automation peer.
    for (auto cls:{L"TrayNotifyWnd",L"ClockButton",L"TrayClockWClass",L"TrayShowDesktopButtonWClass"}) {
        HWND child=nullptr;
        while ((child=FindWindowExW(m.hwnd,child,cls,nullptr))) {
            RECT r{};
            if (IsWindowVisible(child) && GetWindowRect(child,&r))
                if (auto cut=layout::intersect(m.client,pixels(r))) boxes.push_back(m.local(*cut));
        }
    }
}

struct Surface {
    layout::Box client{};
    Occupancy native;
    std::optional<Mapping> map;
    unsigned barCount=0;
    Origin origin() const {
        if (!map) return {};
        MONITORINFO info{};info.cbSize=sizeof(info);
        if (map->hwnd && GetMonitorInfoW(MonitorFromWindow(map->hwnd,MONITOR_DEFAULTTONULL),&info))
            return {info.rcMonitor.left,info.rcMonitor.top};
        return {static_cast<long>(map->client.x),static_cast<long>(map->client.y)};
    }
    bool primary() const {
        if (map) return map->primary;
        // A lone taskbar can render locally even without automation peers.
        return taskbar_ipc::taskbarPid()==GetCurrentProcessId() &&
            !FindWindowW(L"Shell_SecondaryTrayWnd",nullptr);
    }
};
inline void constrain(Surface& view,std::vector<Mapping> const& compatible) {
    if (view.map) {
        if (auto clip=layout::intersect(view.client,view.map->local(view.map->client))) {
            view.client=*clip;
            addTray(*view.map,view.native.boxes);
            return;
        }
        view.map.reset();
    }
    // Reserve all known tray areas while the local host awaits a screen anchor.
    for (auto const& m:compatible) addTray(m,view.native.boxes);
}
inline Surface measure(Grid const& host) {
    Surface view;
    if (!host || !watcher::visible(host) || !layout::validSize(host.ActualWidth(),host.ActualHeight()))
        return view;
    view.client={0,0,host.ActualWidth(),host.ActualHeight()};
    collect(host,host,view.native);
    if (!view.native.ready()) return view;
    auto xr=host.XamlRoot();
    if (!xr || !layout::positive(xr.RasterizationScale())) return view;
    const auto scale=xr.RasterizationScale();
    const auto bars=nativeBars(scale);
    view.barCount=static_cast<unsigned>(bars.size());
    std::vector<Mapping> compatible;
    std::vector<Mapping> onThread;
    for (auto const& bar:bars) {
        if (fullClient(host,bar.map)) compatible.push_back(bar.map);
        if (bar.thread==GetCurrentThreadId()) onThread.push_back(bar.map);
    }
    view.map=locate(host,host,scale,bars);
    if (!view.map && view.native.start) view.map=locate(host,view.native.start,scale,bars);
    if (!view.map && view.native.task) view.map=locate(host,view.native.task,scale,bars);
    if (!view.map && compatible.size()==1) view.map=compatible.front();
    if (!view.map && onThread.size()==1 && fullClient(host,onThread.front())) view.map=onThread.front();
    // A partial taskbar Grid can still be inside a full-size XAML island.
    if (!view.map) {
        auto content=xr.Content().try_as<FrameworkElement>();
        if (content) {
            auto local=watcher::bounds(host,content);
            std::vector<Mapping> islands;
            for (auto const& bar:bars) {
                auto m=bar.map;
                if (std::abs(m.client.width-content.ActualWidth()*scale)>2 ||
                    std::abs(m.client.height-content.ActualHeight()*scale)>2) continue;
                m.x+=local.x*scale;m.y+=local.y*scale;
                islands.push_back(m);
            }
            if (islands.size()==1) view.map=islands.front();
        }
    }
    constrain(view,compatible);
    return view;
}
}

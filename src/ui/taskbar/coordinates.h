#pragma once
#include "tree.h"
#include "native.h"
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include "../../interface/transport.h"
#include <winrt/Windows.UI.Xaml.Automation.Peers.h>
#include <mutex>
#include <oleacc.h>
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
struct Mapping {
    HWND hwnd{};
    layout::Box client{};
    double x=0,y=0,scale=1;
    bool primary=false;
    unsigned index=0;
    layout::Box local(layout::Box rect) const {return fromScreen(rect,x,y,scale);}
};
// Diagnostics may expose the DesktopWindowXamlSource itself as a root.
// Its native child is useful only when its top-level ancestor is a live
// taskbar from this Explorer process (checked against nativeBars).
inline HWND islandWindow(winrt::Windows::Foundation::IInspectable const& source,HRESULT* status=nullptr) noexcept {
    if (!source) return nullptr;
    auto native=source.try_as<IDesktopWindowXamlSourceNative>();
    HWND child{};
    const HRESULT hr=native?native->get_WindowHandle(&child):E_NOINTERFACE;
    if (status) *status=hr;
    if (FAILED(hr)) return nullptr;
    return child;
}
inline HWND taskbarAncestor(HWND child) {
    if (!child || !IsWindow(child)) return nullptr;
    DWORD pid{};
    GetWindowThreadProcessId(child,&pid);
    return pid==GetCurrentProcessId()?GetAncestor(child,GA_ROOT):nullptr;
}
// Diagnostics can announce a source before it has Content, or after the
// TaskbarFrame scan has already finished. Resolve by live XamlRoot identity,
// never by callback order. Weak references stay on the owning UI thread.
struct IslandTrace {
    unsigned live=0,withContent=0,matched=0;
    HRESULT hr=S_FALSE;
};
class IslandLinks {
    using Source=Hosting::DesktopWindowXamlSource;
    std::vector<winrt::weak_ref<Source>> sources;
public:
    void remember(Source const& source) {
        if (!source) return;
        std::erase_if(sources,[](auto const& weak){return !weak.get();});
        for (auto const& weak:sources) if (weak.get()==source) return;
        sources.push_back(winrt::make_weak(source));
    }
    // Reverse lookup runs only in the bridge apartment. Never infer ownership
    // from the monitor, the thread alone, or matching rectangles.
    UIElement contentFor(Bar const& bar,bool probe=false,HRESULT* status=nullptr) {
        auto bridge=reinterpret_cast<HWND>(bar.bridge);
        auto top=reinterpret_cast<HWND>(bar.window);
        if (!bridge || !top || GetWindowThreadProcessId(bridge,nullptr)!=GetCurrentThreadId() ||
            taskbarAncestor(bridge)!=top || GetAncestor(bridge,GA_PARENT)!=top) return nullptr;
        auto matches=[&](Source const& source) {
            auto child=islandWindow(source);
            return child && (child==bridge || IsChild(bridge,child)) && taskbarAncestor(child)==top;
        };
        // Some hosts expose a native object model. This is optional, never
        // interpret an automation peer or an unverified HWND as an Island.
        if (probe) {
            winrt::com_ptr<::IUnknown> object;
            auto hr=AccessibleObjectFromWindow(bridge,OBJID_NATIVEOM,IID_IUnknown,object.put_void());
            if (SUCCEEDED(hr) && object) {
                auto source=object.try_as<Source>();
                if (source && matches(source)) remember(source);
                else hr=E_NOINTERFACE;
            }
            if (status) *status=hr;
        }
        UIElement result{nullptr};
        const auto snapshot=sources;
        for (auto const& weak:snapshot) {
            try {
                auto source=weak.get();
                if (!source || !matches(source)) continue;
                auto content=source.Content();
                if (!content || !content.XamlRoot() || !matches(source)) continue;
                if (result && result!=content) return nullptr;
                result=content;
            } catch (winrt::hresult_error const&) {}
        }
        return result;
    }
    HWND find(UIElement const& target,IslandTrace* trace=nullptr) const {
        auto root=target?target.XamlRoot():XamlRoot{nullptr};
        if (!root) return nullptr;
        // Reading Content may dispatch further diagnostics callbacks.
        const auto snapshot=sources;
        for (auto const& weak:snapshot) {
            try {
                auto source=weak.get();
                if (!source) continue;
                if (trace) ++trace->live;
                auto content=source.Content();
                if (trace && content) ++trace->withContent;
                if (!content || content.XamlRoot()!=root) continue;
                if (trace) ++trace->matched;
                auto child=islandWindow(source,trace?&trace->hr:nullptr);
                if (taskbarAncestor(child)) return child;
            } catch (winrt::hresult_error const& ex) {
                if (trace) trace->hr=ex.code();
                // Closed or detached while its replacement is being attached.
            }
        }
        return nullptr;
    }
};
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
    unsigned barCount=0,anchorCount=0,localPeers=0;
    Match identity;
    const wchar_t* source=L"none";
    bool precise=false;
    std::vector<Anchor> anchors;
    double scale=1;
    Origin origin() const {
        if (identity.bar) {
            MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
            if (GetMonitorInfoW(reinterpret_cast<HMONITOR>(identity.bar->monitor),&monitor))
                return {monitor.rcMonitor.left,monitor.rcMonitor.top};
        }
        if (!map) return {};
        MONITORINFO info{};info.cbSize=sizeof(info);
        if (map->hwnd && GetMonitorInfoW(MonitorFromWindow(map->hwnd,MONITOR_DEFAULTTONULL),&info))
            return {info.rcMonitor.left,info.rcMonitor.top};
        return {static_cast<long>(map->client.x),static_cast<long>(map->client.y)};
    }
    bool primary() const {
        if (identity.bar) return identity.bar->primary;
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
inline Surface measure(Grid const& host,HWND island=nullptr,Lifecycle* lifetime=nullptr,
                       std::shared_ptr<int> const& token={},bool allowElimination=false,PointerHit hit={}) {
    Surface view;
    if (!host || !watcher::visible(host) || !layout::validSize(host.ActualWidth(),host.ActualHeight()))
        return view;
    view.client={0,0,host.ActualWidth(),host.ActualHeight()};
    collect(host,host,view.native);
    if (!view.native.ready()) return view;
    auto xr=host.XamlRoot();
    if (!xr || !layout::positive(xr.RasterizationScale())) return view;
    if (!lifetime || !token) return view;
    Evidence e;
    e.host=view.client;
    view.scale=e.scale=xr.RasterizationScale();
    e.start=view.native.startBox;
    e.hit=hit;
    auto root=xr.Content();
    auto content=root?root.try_as<FrameworkElement>():FrameworkElement{nullptr};
    auto top=taskbarAncestor(island);
    e.window=reinterpret_cast<uintptr_t>(top);
    // A full-width bridge alone proves nothing about an arbitrary Grid.
    // Require the live Island child to be on its actual HWND parent chain.
    if (top) {
        auto child=island;
        for (unsigned i=0;child && child!=top && i<32;++i) {
            auto parent=GetAncestor(child,GA_PARENT);
            if (parent==top) e.bridge=reinterpret_cast<uintptr_t>(child);
            child=parent;
        }
    }
    if (content && layout::validSize(content.ActualWidth(),content.ActualHeight())) {
        try {
            auto local=watcher::bounds(host,content);
            e.island={local.x,local.y,content.ActualWidth(),content.ActualHeight()};
        } catch (winrt::hresult_error const&) {}
    }
    auto probe=[&](FrameworkElement const& element) {
        if (!element) return;
        if (auto rect=screenRect(element)) {
            try {e.anchors.push_back({*rect,watcher::bounds(element,host)});}
            catch (winrt::hresult_error const&) {e.anchors.push_back({*rect,{}});}
        }
    };
    auto probeGeometry=[&] {
        probe(host);
        probe(view.native.start);
        for (auto const& item:view.native.probes) probe(item);
        if (e.anchors.empty()) if (auto rect=projectedRect(host)) e.anchors.push_back({*rect,e.host});
        view.localPeers=static_cast<unsigned>(std::erase_if(e.anchors,[&](auto const& a){
            return localPeer(a,e.scale,e.island);
        }));
        view.anchorCount=static_cast<unsigned>(e.anchors.size());
    };
    if (!e.window) probeGeometry();
    auto result=lifetime->bind(token,e,GetCurrentThreadId(),allowElimination);
    view.barCount=result.count;
    view.identity=result.identity;
    view.source=result.source;
    if (view.identity.bar) {
        const auto& b=*view.identity.bar;
        // Only ask peers for projection when the direct match needs it.
        auto origin=preciseHost(b,e);
        if (e.window && !origin) {
            probeGeometry();
            origin=preciseHost(b,e);
        }
        if (origin) {
            view.map=Mapping{reinterpret_cast<HWND>(b.window),b.client,origin->x,origin->y,e.scale,b.primary,b.index};
            constrain(view,{});
            view.precise=view.map.has_value();
        }
    }
    view.anchors=std::move(e.anchors);
    return view;
}
}

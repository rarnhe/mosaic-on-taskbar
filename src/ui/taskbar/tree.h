#pragma once
#include "../shared/identity.h"
#include "intervals.h"
#include <array>
#include "../watcher/gap_sensor.h"
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>

namespace taskbar {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
inline constexpr wchar_t layerName[]=L"MosaicTaskbarOverlay";
inline bool trayFrame(std::wstring_view type,std::wstring_view name) {
    return type==L"SystemTray.SystemTrayFrame" || type==L"SystemTray.SysTrayFrame" || name==L"SystemTrayFrame" ||
           name==L"SystemTrayFrameGrid" || name==L"TrayFrame";
}
inline bool candidate(std::wstring_view type,std::wstring_view name) {
    return watcher::startIdentity(name,type) || name==L"TaskbarFrameRepeater" ||
        type==L"Taskbar.TaskbarFrame" || name==L"TaskbarFrame" || trayFrame(type,name);
}
inline FrameworkElement target(FrameworkElement const& item) {
    auto type=winrt::get_class_name(item);
    auto name=item.Name();
    if (trayFrame(type,name)) return item;
    if (!watcher::startIdentity(name,type,Automation::AutomationProperties::GetAutomationId(item))) return nullptr;
    Grid best{nullptr};
    for (auto n=watcher::parent(item);n;n=watcher::parent(n)) {
        if (auto g=n.try_as<Grid>();g && g.Name()!=L"TaskbarFrameRepeater") {
            best=g;
            if (g.Name()==L"RootGrid") return g;
        }
        if (winrt::get_class_name(n)==L"Taskbar.TaskbarFrame") break;
    }
    return best;
}
struct ScanResult {
    unsigned visited=0,named=0,truncated=0;
    std::vector<FrameworkElement> targets;
};
inline void discover(DependencyObject const& node,ScanResult& result,unsigned depth,Grid ancestor=nullptr) {
    if (!node || depth>80 || result.visited>=4096) {++result.truncated;return;}
    ++result.visited;
    if (auto e=node.try_as<FrameworkElement>()) {
        if (e.Name()==layerName) return;
        // An Island may expose logical children before parent pointers work.
        // Keep the actual traversal ancestor for this branch of the scan.
        if (auto g=e.try_as<Grid>();g && g.Name()!=L"TaskbarFrameRepeater" &&
            (!ancestor || g.Name()==L"RootGrid")) ancestor=g;
        auto host=target(e);
        if (ancestor && watcher::startIdentity(e.Name(),winrt::get_class_name(e),
            Automation::AutomationProperties::GetAutomationId(e))) host=ancestor;
        if (host) {
            ++result.named;
            if (std::find(result.targets.begin(),result.targets.end(),host)==result.targets.end())
                result.targets.push_back(host);
        }
    }
    watcher::children(node,[&](auto const& c){discover(c,result,depth+1,ancestor);});
}
inline ScanResult scan(DependencyObject const& node) {
    ScanResult result;discover(node,result,0);return result;
}
struct Occupancy {
    std::vector<layout::Box> boxes;
    FrameworkElement start{nullptr};
    unsigned budget=4096;
    bool complete=true;
};
inline void collect(DependencyObject const& node,Grid const& host,Occupancy& out,unsigned depth=0) {
    if (!node || !out.complete) return;
    if (depth>80 || !out.budget) {out.complete=false;return;}
    --out.budget;
    if (auto e=node.try_as<FrameworkElement>()) {
        auto name=e.Name();
        if (name==layerName || e.Visibility()!=Visibility::Visible) return;
        auto type=winrt::get_class_name(e);
        auto id=Automation::AutomationProperties::GetAutomationId(e);
        const bool start=watcher::startIdentity(name,type,id);
        const bool tray=trayFrame(type,name);
        auto box=watcher::bounds(e,host);
        bool wrapper=tray && box.width>=host.ActualWidth()-0.5 && box.height>=host.ActualHeight()-0.5;
        bool occupied=start || WeatherButton(type) || name==L"AugmentedEntryPointButton" ||
            name==L"WidgetsButton" || name==L"SearchBox" || name==L"ShowDesktopButton" ||
            watcher::taskIconIdentity(name,type,id) || (tray && !wrapper) ||
            (std::wstring_view(type).starts_with(L"SystemTray.") && !wrapper && !e.try_as<Panel>()) ||
            (e.IsHitTestVisible() && e.try_as<Primitives::ButtonBase>());
        if (occupied && layout::validSize(box.width,box.height)) {
            // Transparent hit targets are occupied too. Skip the decoration below a known button.
            out.boxes.push_back(box);
            if (start) out.start=e;
            return;
        }
    }
    watcher::children(node,[&](auto const& c){ collect(c,host,out,depth+1); });
}
struct Retry {
    using Clock=std::chrono::steady_clock;
    inline static constexpr std::array<unsigned,6> delays{0,1,2,4,8,15};
    unsigned attempts=0;
    Clock::time_point next{};
    bool due(Clock::time_point now) const { return attempts<delays.size() && now>=next; }
    void scanned(Clock::time_point now,bool found) {
        if (found) { attempts=static_cast<unsigned>(delays.size()); return; }
        if (attempts<delays.size()) ++attempts;
        if (attempts<delays.size()) next=now+std::chrono::seconds(delays[attempts]);
    }
    void reset() { attempts=0; next={}; }
};
struct Root {
    winrt::weak_ref<DependencyObject> node;
    Retry retry;
};
}

#pragma once
#include "../bridge/identity.h"
#include "intervals.h"
#include <array>
#include "../watcher/tree_read.h"
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>

namespace taskbar {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
inline bool trayFrame(std::wstring_view type,std::wstring_view name) {
    return type==L"SystemTray.SystemTrayFrame" || type==L"SystemTray.SysTrayFrame" || name==L"SystemTrayFrame" ||
           name==L"SystemTrayFrameGrid" || name==L"TrayFrame";
}
inline bool frame(std::wstring_view type,std::wstring_view name) {
    return type==L"Taskbar.TaskbarFrame" || name==L"TaskbarFrame";
}
inline bool startButton(std::wstring_view name,std::wstring_view type,std::wstring_view id) {
    return watcher::startIdentity(name,type,id) || (name==L"LaunchListButton" && id.empty());
}
inline bool candidate(std::wstring_view type,std::wstring_view name) {
    return startButton(name,type,{}) || frame(type,name) || name==L"TaskbarFrameRepeater" ||
        trayFrame(type,name) || type.starts_with(L"Taskbar.TaskListButton") ||
        type.starts_with(L"Taskbar.TaskListLabeledButton");
}
struct ScanResult {
    unsigned visited=0,named=0,truncated=0;
    Grid host{nullptr};
    std::vector<Grid> hosts;
    void add(Grid const& grid,bool preferred=false) {
        if (!grid) return;
        if (!host || preferred) host=grid;
        if (std::find(hosts.begin(),hosts.end(),grid)==hosts.end()) hosts.push_back(grid);
    }
    std::vector<FrameworkElement> trays;
};
// Follow the actual traversal path: parent APIs may be incomplete in an Island.
// Select the shared Grid above the repeater, never a button template's RootGrid.
struct Branch {
    Grid grid{nullptr};
    bool inFrame=false,firstGrid=false;
    void consider(Grid const& next) {
        auto length=[](Grid const& g) {return (std::max)(g.ActualWidth(),g.ActualHeight());};
        if (firstGrid || !grid || length(next)>length(grid) ||
            (length(next)==length(grid) && next.Name()==L"RootGrid" && grid.Name()!=L"RootGrid"))
            grid=next;
        firstGrid=false;
    }
};
inline void discover(DependencyObject const& node,ScanResult& result,unsigned depth,Branch path={}) {
    if (!node || depth>80 || result.visited>=4096) {++result.truncated;return;}
    ++result.visited;
    if (auto e=node.try_as<FrameworkElement>()) {
        const auto name=e.Name();
        const auto type=winrt::get_class_name(e);
        if (trayFrame(type,name)) {
            ++result.named;
            result.trays.push_back(e);
            return;
        }
        if (frame(type,name)) {
            path.inFrame=true;
            path.firstGrid=true;
        }
        const bool repeater=name==L"TaskbarFrameRepeater";
        const auto id=Automation::AutomationProperties::GetAutomationId(e);
        const bool start=startButton(name,type,id);
        const bool app=watcher::taskIconIdentity(name,type,id) &&
            (path.inFrame || std::wstring_view(type).starts_with(L"Taskbar.TaskList"));
        if (repeater || start || app) {
            ++result.named;
            result.add(path.grid,repeater);
            // Its children cannot be better mount points. Occupancy is read
            // separately on every layout tick, even if items arrive later.
            if (path.grid) return;
        }
        if (!repeater && !start && !app)
            if (auto g=e.try_as<Grid>()) {
                path.consider(g);
                if (path.inFrame && name==L"RootGrid" && path.grid==g) result.add(g);
            }
    }
    watcher::children(node,[&](auto const& c){discover(c,result,depth+1,path);});
}
inline ScanResult scan(DependencyObject const& node) {
    ScanResult result;discover(node,result,0);return result;
}
struct Occupancy {
    std::vector<FrameworkElement> probes;
    std::vector<layout::Box> group;
    std::vector<layout::Box> boxes;
    FrameworkElement start{nullptr},task{nullptr};
    std::optional<layout::Box> startBox;
    unsigned budget=4096;
    bool complete=true,structure=false;
    bool ready() const { return complete && (structure || start || task); }
};
inline void collect(DependencyObject const& node,Grid const& host,Occupancy& out,
                    unsigned depth=0,bool inRepeater=false) {
    if (!node || !out.complete) return;
    if (depth>80 || !out.budget) {out.complete=false;return;}
    --out.budget;
    auto descend=[&] {
        watcher::children(node,[&](auto const& c){collect(c,host,out,depth+1,inRepeater);});
    };
    const auto e=node.try_as<FrameworkElement>();
    if (!e) return descend();
    const auto name=e.Name();
    if (e.Visibility()!=Visibility::Visible) return;
    const auto type=winrt::get_class_name(e);
    if (name==L"TaskbarFrameRepeater") {inRepeater=true;out.structure=true;}
    if (frame(type,name) || (e==host && name==L"RootGrid")) out.structure=true;
    if (e==host || frame(type,name) || name==L"TaskbarFrameRepeater") return descend();

    const auto id=Automation::AutomationProperties::GetAutomationId(e);
    const bool start=startButton(name,type,id);
    const bool tray=trayFrame(type,name) || name==L"DateTimeIcon" || name==L"ClockButton" ||
        name==L"DateTimeButton" || name==L"NotificationCenterButton" ||
        (std::wstring_view(type).starts_with(L"SystemTray.") && !e.try_as<Panel>());
    const bool widget=WidgetButton(type) || name==L"AugmentedEntryPointButton" || name==L"WidgetsButton";
    // Policy-disabled Widgets can leave an inert placeholder in the tree.
    if (widget && !e.IsHitTestVisible() && e.Opacity()==0) return;
    const bool button=e.IsHitTestVisible() && e.try_as<Primitives::ButtonBase>();
    const bool task=watcher::taskIconIdentity(name,type,id);
    if (!start && !task && !tray && !widget && !button && name!=L"SearchBox" && name!=L"ShowDesktopButton")
        return descend();

    const auto b=watcher::bounds(e,host);
    if (!layout::validSize(b.width,b.height)) return descend();
    const bool full=host.ActualHeight()>host.ActualWidth() ?
        b.height>=host.ActualHeight()-0.5 : b.width>=host.ActualWidth()-0.5;
    if ((tray || widget) && full) return descend();
    if (!start && !tray && !widget && !e.IsHitTestVisible() && e.Opacity()==0) return;
    if (start || (!full && !widget && !tray && (task || (button && inRepeater) || name==L"SearchBox"))) out.group.push_back(b);
    if (!full && !start && (task || tray || widget || (button && inRepeater) || name==L"SearchBox")
        && out.probes.size()<6) out.probes.push_back(e);
    if (start) {out.start=e;out.startBox=b;}
    else if (!widget && !tray && !full && !out.task && (task || (button && inRepeater))) out.task=e;

    // Look through generic buttons and toggles for nested Start/app controls.
    // A full-bar wrapper must not consume all the space between its children.
    const bool toggle=name==L"ExperienceToggleButton" || type==L"Taskbar.ExperienceToggleButton";
    if (!start && !widget && !tray && (toggle || (button && !task) || full)) {
        const auto before=out.boxes.size();
        descend();
        if (full && out.boxes.size()>before) return;
        out.boxes.resize(before);
    }
    // Preserve the outer hit area, including transparent interactive padding.
    out.boxes.push_back(b);
}
struct Retry {
    using Clock=std::chrono::steady_clock;
    inline static constexpr std::array<unsigned,10> delays{0,50,100,200,400,800,1600,3200,6400,15000};
    unsigned attempts=0;
    Clock::time_point next{};
    bool due(Clock::time_point now) const { return attempts<delays.size() && now>=next; }
    void scanned(Clock::time_point now,bool found) {
        if (found) { attempts=static_cast<unsigned>(delays.size()); return; }
        if (attempts<delays.size()) ++attempts;
        if (attempts<delays.size()) next=now+std::chrono::milliseconds(delays[attempts]);
    }
    void reset() { attempts=0; next={}; }
};
struct Root {
    winrt::weak_ref<DependencyObject> node;
    Retry retry;
};
}

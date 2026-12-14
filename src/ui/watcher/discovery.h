#pragma once
#include "../shared/identity.h"
#include "gap_sensor.h"
#include <array>
#include <vector>

namespace discovery {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
inline constexpr std::wstring_view panelName=L"ExperienceToggleButtonRootPanel";
inline bool candidate(std::wstring_view type,std::wstring_view name) {
    return WeatherButton(type) || name==panelName || layout::weatherGrid(name);
}
struct Parts { Panel panel{nullptr}; Grid grid{nullptr}; };
inline Parts parts(FrameworkElement const& button) {
    Parts result;
    watcher::children(button,[&](DependencyObject const& child) {
        if (result.grid) return;
        if (auto panel=child.try_as<Panel>();panel && panel.Name()==panelName) {
            for (auto const& c:panel.Children())
                if (auto g=c.try_as<Grid>();g && layout::weatherGrid(g.Name())) {
                    result=Parts{panel,g}; break;
                }
        }
    });
    return result;
}
// Prefer the exact runtime class. If the projection/class string differs,
// require BOTH native names and the same direct parent/child relationship.
inline FrameworkElement target(FrameworkElement const& element) {
    for (DependencyObject node=element;node;node=watcher::parent(node)) {
        if (auto e=node.try_as<FrameworkElement>();e && WeatherButton(winrt::get_class_name(e))) return e;
    }
    Panel panel{nullptr};
    if (element.Name()==panelName) panel=element.try_as<Panel>();
    else if (layout::weatherGrid(element.Name())) {
        panel=element.Parent().try_as<Panel>();
        if (!panel) panel=watcher::parent(element).try_as<Panel>();
    }
    if (!panel || panel.Name()!=panelName) return nullptr;
    for (auto node:{panel.Parent(),watcher::parent(panel)}) {
        if (auto parent=node.try_as<FrameworkElement>();parent && parts(parent).panel==panel) return parent;
    }
    return nullptr;
}
struct ScanResult {
    unsigned visited=0, named=0, truncated=0;
    std::vector<FrameworkElement> targets;
};
inline void scanNode(DependencyObject const& node,unsigned depth,unsigned& budget,ScanResult& result) {
    if (!node) return;
    if (!budget || depth>80) { ++result.truncated; return; }
    --budget; ++result.visited;
    if (auto e=node.try_as<FrameworkElement>()) {
        const bool named=candidate(winrt::get_class_name(e),e.Name());
        if (named) ++result.named;
        // A root traversal knows the actual parent directly. Do not depend on
        // GetParent being populated while a template is still attaching.
        FrameworkElement button{nullptr};
        if (WeatherButton(winrt::get_class_name(e)) || parts(e).grid) button=e;
        else if (named) button=target(e);
        if (button && std::find(result.targets.begin(),result.targets.end(),button)==result.targets.end())
            result.targets.push_back(button);
    }
    watcher::children(node,[&](auto const& child) { if (budget) scanNode(child,depth+1,budget,result); });
}
inline ScanResult scan(DependencyObject const& root,unsigned budget=4096) {
    ScanResult result;
    scanNode(root,0,budget,result);
    if (!budget) ++result.truncated;
    return result;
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

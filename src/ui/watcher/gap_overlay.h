#pragma once
#include "gap_sensor.h"

namespace watcher {
// Parent APIs can be incomplete during XAML Islands/template initialization.
// Bounded logical + visual traversal is a fallback, not a name-only match.
inline Grid commonGrid(FrameworkElement const& button,FrameworkElement const& start,DependencyObject const& root) {
    if (!button || !start || !root) return nullptr;
    // Choose the nearest shared Grid above the weather button, not its
    // RootPanel or ItemsRepeater. Both endpoints must be in this subtree.
    for (auto n=parent(button);n;n=parent(n)) {
        if (auto g=n.try_as<Grid>();g && g.Name()!=L"TaskbarFrameRepeater" && containsNode(g,start) && containsNode(root,g)) return g;
        if (n==root) break;
    }
    if (auto g=root.try_as<Grid>();g && g.Name()!=L"TaskbarFrameRepeater" && containsNode(g,button) && containsNode(g,start)) return g;
    return nullptr;
}
inline constexpr wchar_t gapOverlayName[]=L"WeatherStartGapOverlay";
inline std::optional<Region> sharedGap(Panel const& host,Grid const& weather,
                                       FrameworkElement const& start,FrameworkElement const& button,
                                       layout::GapSide side=layout::GapSide::rightOfWeather,Panel weatherPanel=nullptr,bool vertical=false) {
    const auto s=layout::flow(bounds(start,host),vertical),b=layout::flow(bounds(button,host),vertical);
    const auto viewport=layout::flow({0,0,host.ActualWidth(),host.ActualHeight()},vertical);
    const bool leftAligned=side==layout::GapSide::leftOfWeather;
    const auto leftWeather=leftAligned && !vertical?bounds(leftWeatherEdge(weather,weatherPanel),host):b;
    auto area=leftAligned?layout::clearGap(s,leftWeather,b,viewport):layout::clearGap(b,s,b,viewport);
    if (!area) return {};
    const double left=(std::max)(area->x,leftAligned?s.x+s.width+layout::startClearance:b.x+b.width);
    const double right=(std::min)(area->x+area->width,leftAligned?leftWeather.x:s.x-layout::startClearance);
    area->x=left;area->width=right-left;
    if (!layout::validSize(area->width,area->height)) return {};
    auto result=finishRegion(host,layout::flow(*area,vertical));
    if (result) result->vertical=vertical;
    return result;
}
// Left alignment can place the weather and apps in different branches.
 // Inspect all common Grids, including a root traversal if parent links
 // are incomplete. Choose the widest actually usable gap; ties retain
 // the nearest ancestor. Never modify native clipping or layout.
inline Grid leftGapHost(FrameworkElement const& button,FrameworkElement const& edge,
                        DependencyObject const& root,Grid const& weather,Panel const& panel,
                        std::wstring* trace=nullptr,bool vertical=false) {
    Grid best{nullptr};double width=0;
    std::vector<Grid> seen;
    auto consider=[&](Grid const& g) {
        if (!g || g==panel || g.Name()==L"TaskbarFrameRepeater" ||
            !visible(g) || std::find(seen.begin(),seen.end(),g)!=seen.end()) return;
        seen.push_back(g);
        if (!containsNode(g,button) || !containsNode(g,edge)) return;
        auto candidate=sharedGap(g,weather,edge,button,layout::GapSide::leftOfWeather,panel,vertical);
        if (trace && seen.size()<=32) *trace+=L" | "+std::wstring(g.Name().c_str())+
            L" size="+std::to_wstring(g.ActualWidth())+L"x"+std::to_wstring(g.ActualHeight())+
            L" usable="+std::to_wstring(candidate?layout::flow(candidate->area,vertical).width:0);
        if (candidate && layout::flow(candidate->area,vertical).width>width+0.5) {best=g;width=layout::flow(candidate->area,vertical).width;}
    };
    bool reachedRoot=false;
    for (auto p=parent(button);p;p=parent(p)) {
        if (auto g=p.try_as<Grid>();g && containsNode(root,g)) consider(g);
        if (p==root) {reachedRoot=true;break;}
    }
    if (reachedRoot && best) return best;
    // Descend only through branches containing both endpoints.
    auto walk=[&](auto&& self,DependencyObject const& node,unsigned& budget,unsigned depth)->void {
        if (!node || !budget || depth>80) return;
        --budget;
        if (!containsNode(node,button) || !containsNode(node,edge)) return;
        if (auto g=node.try_as<Grid>()) consider(g);
        children(node,[&](DependencyObject const& child){self(self,child,budget,depth+1);});
    };
    unsigned budget=4096;walk(walk,root,budget,0);
    return best;
}
class GapOverlay {
    layout::GapStability stability;
    winrt::weak_ref<Grid> owner;
    Canvas canvas{nullptr};
    const wchar_t* reason=L"idle";
    std::wstring hostTrace;
    layout::GapClock::time_point nextTrace{};
    void detach() {
        if (canvas) {
            canvas.Opacity(0);
            auto p=parent(canvas);
            auto host=p?p.try_as<Panel>():owner.get().try_as<Panel>();
            if (p && !host) throw winrt::hresult_error(E_UNEXPECTED,L"Unsupported gap overlay parent");
            uint32_t i{};
            if (host && host.Children().IndexOf(canvas,i)) host.Children().RemoveAt(i);
        }
        canvas=nullptr;owner={};
    }
    bool ensure(Grid const& host) {
        uint32_t i{};
        if (canvas && owner.get()==host && host.Children().IndexOf(canvas,i)) return true;
        detach();
        for (auto const& child:host.Children())
            if (auto e=child.try_as<FrameworkElement>();e && e.Name()==gapOverlayName) return false;
        canvas=Canvas{};
        owner=winrt::make_weak(host);
        canvas.Name(gapOverlayName);
        canvas.HorizontalAlignment(HorizontalAlignment::Stretch);
        canvas.VerticalAlignment(VerticalAlignment::Stretch);
        canvas.IsHitTestVisible(false);
        canvas.Opacity(0);
        Canvas::SetZIndex(canvas,100);
        // Canvas does not contribute its children's desired size to Grid.
        // Span the existing cells without modifying any system definitions.
        Grid::SetRowSpan(canvas,(std::max)(1,static_cast<int>(host.RowDefinitions().Size())));
        Grid::SetColumnSpan(canvas,(std::max)(1,static_cast<int>(host.ColumnDefinitions().Size())));
        host.Children().Append(canvas);
        return true;
    }
public:
    const wchar_t* status() const {return reason;}
    unsigned samples() const {return stability.samples();}
    Canvas element() const {return canvas;}
    std::wstring takeTrace() {auto result=std::move(hostTrace);hostTrace.clear();return result;}
    void reset() {detach();stability.reset();reason=L"idle";}
    std::optional<Region> sample(GapSensor& sensor,Grid const& weather,FrameworkElement const& button,
                                 Panel const& panel,layout::GapClock::time_point now) {
        auto const& reading=sensor.measurement();
        if (!stability.observe(reading,now)) {
            detach();reason=reading?L"measuring stable gap":L"taskbar gap unavailable";return {};
        }
        auto edge=sensor.edgeElement();
        const bool left=sensor.gapSide()==layout::GapSide::leftOfWeather;
        const bool diagnose=left && now>=nextTrace;
        if (diagnose) {nextTrace=now+std::chrono::seconds(2);hostTrace=L"left host candidates";}
        auto host=left?leftGapHost(button,edge,sensor.rootElement(),weather,panel,diagnose?&hostTrace:nullptr,sensor.isVertical()):
            commonGrid(button,edge,sensor.rootElement());
        if (diagnose) hostTrace+=L" selected="+(host?std::wstring(host.Name().c_str()):L"none");
        if (!host || host==panel || !visible(host)) {
            detach();reason=L"shared taskbar Grid unavailable";return {};
        }
        // Preflight before inserting a child: a narrow/fully clipped gap must
        // not trigger repeated attach/remove cycles on every 50ms frame.
        auto candidate=sharedGap(host,weather,edge,button,sensor.gapSide(),panel,sensor.isVertical());
        if (!candidate) {
            detach();reason=L"no clear shared Grid space";return {};
        }
        if (!ensure(host)) {reason=L"foreign gap overlay";return {};}
        // Re-read live geometry in the actual mount coordinate system.
        // Use the live outer button edge in center alignment, and the
        // live weather background edge in left alignment.
        if (!layout::validSize(canvas.ActualWidth(),canvas.ActualHeight())) {
            reason=L"awaiting shared Grid overlay layout";return {};
        }
        auto region=sharedGap(canvas,weather,edge,button,sensor.gapSide(),panel,sensor.isVertical());
        if (!region) {canvas.Opacity(0);reason=L"shared Grid gap clipped";return {};}
        if (canvas.Opacity()!=1) canvas.Opacity(1);
        region->sharedOverlay=true;
        reason=L"shared Grid gap ready";
        return region;
    }
};
}

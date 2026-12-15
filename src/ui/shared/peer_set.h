#pragma once
#include "native_peer.h"
#include <vector>

namespace native_peer {
// Native rich-mode peers are ContentGrid siblings in P1.1, or children of
// the owned shared-Grid Canvas in P2. Only our own properties are written.
inline void hide(FrameworkElement const& e) {
    if (e && e.Opacity()!=0) e.Opacity(0);
}
class PeerSet {
    winrt::weak_ref<Panel> parent;
    std::vector<FrameworkElement> owned;
    bool markFirst=true;
public:
    bool begin(Panel const& host,Grid const& weather,bool privateLayer=false) {
        // Sibling slices share the single owned taskbar layer. Other hosts
        // still reject a marker left by a different session.
        if (!privateLayer && (hasMarker(host) || hasMarker(weather))) return false;
        markFirst=!privateLayer;
        parent=winrt::make_weak(host); return true;
    }
    void append(FrameworkElement const& e) {
        auto host=parent.get();
        if (!host) throw winrt::hresult_error(E_UNEXPECTED);
        if (markFirst && owned.empty()) e.Name(Marker);
        e.HorizontalAlignment(HorizontalAlignment::Left);
        e.VerticalAlignment(VerticalAlignment::Center);
        e.IsHitTestVisible(false);
        e.Opacity(0);
        e.RenderTransform(Media::TranslateTransform{});
        e.Clip(Media::RectangleGeometry{});
        owned.push_back(e);
        host.Children().Append(e);
    }
    bool intact(Panel const& host) const {
        if (parent.get()!=host || owned.empty()) return false;
        for (auto const& e:owned) {
            uint32_t i{};
            if (!host.Children().IndexOf(e,i)) return false;
        }
        return true;
    }
    void hideAll() { for (auto const& e:owned) hide(e); }
    void remove() {
        for (auto const& e:owned) {
            auto p=watcher::parent(e);
            auto host=p?p.try_as<Panel>():parent.get();
            if (p && !host) throw winrt::hresult_error(E_UNEXPECTED,L"Owned display has an unsupported parent");
            uint32_t i{};
            if (host && host.Children().IndexOf(e,i)) host.Children().RemoveAt(i);
        }
        owned.clear(); parent={};
    }
    std::vector<FrameworkElement> const& elements() const { return owned; }
};
// Translate an already arranged native peer exactly as the baseline does.
// Clip only the owned peer, in its local coordinates. A marquee copy outside
// the viewport is a valid invisible frame, not a layout failure.
inline bool placeClipped(FrameworkElement const& e,watcher::Region const& region,
                         double x,double y,double expectedWidth,double expectedHeight) {
    auto current=bounds(e,region.host);
    if (!layout::validSize(current.width,current.height) ||
        std::abs(current.width-expectedWidth)>0.5 || std::abs(current.height-expectedHeight)>0.5) {
        hide(e); return false;
    }
    auto move=e.RenderTransform().as<Media::TranslateTransform>();
    const double dx=x-current.x,dy=y-current.y;
    if (std::abs(dx)>0.125) move.X(move.X()+dx);
    if (std::abs(dy)>0.125) move.Y(move.Y()+dy);
    auto actual=bounds(e,region.host);
    if (std::abs(actual.x-x)>0.5 || std::abs(actual.y-y)>0.5) { hide(e); return false; }
    auto visible=layout::intersect(actual,region.area);
    if (!visible) { hide(e); return true; }
    auto clip=e.Clip().as<Media::RectangleGeometry>();
    winrt::Windows::Foundation::Rect rect{
        static_cast<float>(visible->x-actual.x),static_cast<float>(visible->y-actual.y),
        static_cast<float>(visible->width),static_cast<float>(visible->height)};
    auto old=clip.Rect();
    if (old.X!=rect.X || old.Y!=rect.Y || old.Width!=rect.Width || old.Height!=rect.Height) clip.Rect(rect);
    if (e.Opacity()!=1) e.Opacity(1);
    return true;
}
}

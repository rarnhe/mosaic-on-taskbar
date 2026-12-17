#pragma once
#include "region.h"

namespace taskbar {
// One measurement only. Window and monitor tokens are never used as sort keys.
struct Bar {
    uintptr_t window=0,monitor=0;
    layout::Box client{};
    bool primary=false,sameThread=false;
    unsigned index=0,thread=0;
    bool active=true;
};
struct Anchor {
    layout::Box screen,local;
};
struct Evidence {
    uintptr_t window=0;
    std::vector<Anchor> anchors;
    layout::Box host{},island{};
    double scale=1;
};
struct Match {
    std::optional<Bar> bar;
    const wchar_t* method=L"unresolved";
    unsigned votes=0;
};
inline bool sameBar(Bar const& a,Bar const& b) {
    return a.window==b.window && a.monitor==b.monitor && a.primary==b.primary;
}
inline bool centerInside(layout::Box r,layout::Box box) {
    const double x=r.x+r.width/2,y=r.y+r.height/2;
    return layout::validSize(r.width,r.height) &&
        x>=box.x && x<box.x+box.width && y>=box.y && y<box.y+box.height;
}
inline bool sizeMatches(layout::Box screen,layout::Box local,double scale,double tolerance) {
    return layout::validSize(local.width,local.height) &&
        std::abs(screen.width-local.width*scale)<=tolerance &&
        std::abs(screen.height-local.height*scale)<=tolerance;
}
inline Match identify(std::vector<Bar> const& bars,Evidence const& e,
                      std::optional<Bar> const& previous={}) {
    for (auto const& b:bars) if (e.window && e.window==b.window)
        return {b,L"island-hwnd"};

    // A cropped button can still identify the screen. A point on a shared
    // edge belongs to just one half-open client rectangle.
    const Bar* cached=nullptr;
    const Bar* winner=nullptr;
    unsigned votes=0,total=0;
    for (auto const& b:bars) {
        if (previous && sameBar(*previous,b)) cached=&b;
        unsigned n=0;
        for (auto const& a:e.anchors) if (centerInside(a.screen,b.client)) ++n;
        total+=n;
        if (n>votes) {winner=&b;votes=n;}
    }
    if (winner && votes>total-votes) return {*winner,L"physical-center",votes};
    if (cached) return {*cached,L"cached"};
    if (total) return {{},L"conflicting-centers",votes};

    // A dispatcher belonging exclusively to one native class can distinguish
    // the primary from equal-width secondary bars. Shared threads give no role.
    bool primary=false,secondary=false;
    for (auto const& b:bars) if (b.sameThread) {
        if (b.primary) primary=true; else secondary=true;
    }
    auto unique=[&](layout::Box extent,double tolerance)->Match {
        const Bar* only=nullptr;
        unsigned count=0;
        for (auto const& b:bars) {
            if (!sizeMatches(b.client,extent,e.scale,tolerance)) continue;
            if (primary!=secondary && b.primary!=primary) continue;
            ++count;only=&b;
        }
        if (count==1) return {*only,primary!=secondary?L"class-size":L"unique-size"};
        return {};
    };
    auto result=unique(e.host,1);
    if (!result.bar) result=unique(e.island,2);
    if (!result.bar && primary!=secondary) {
        for (auto const& b:bars) if (b.sameThread &&
            (sizeMatches(b.client,e.host,e.scale,1) || sizeMatches(b.client,e.island,e.scale,2))) {
            if (result.bar) return {};
            result={b,L"thread-size"};
        }
    }
    return result;
}
// Identity alone never authorizes using a cropped peer to translate geometry.
inline std::optional<layout::Box> preciseHost(Bar const& bar,Evidence const& e) {
    auto const& c=bar.client;
    if (sizeMatches(c,e.host,e.scale,1)) return c;
    auto projected=[&](double x,double y)->std::optional<layout::Box> {
        layout::Box box{x,y,e.host.width*e.scale,e.host.height*e.scale};
        if (layout::intersect(box,c)) return box;
        return {};
    };
    if (sizeMatches(c,e.island,e.scale,2))
        return projected(c.x+e.island.x*e.scale,c.y+e.island.y*e.scale);
    for (auto const& a:e.anchors) {
        if (!centerInside(a.screen,c) || !sizeMatches(a.screen,a.local,e.scale,2)) continue;
        if (auto box=projected(a.screen.x-a.local.x*e.scale,a.screen.y-a.local.y*e.scale)) return box;
    }
    return {};
}
}

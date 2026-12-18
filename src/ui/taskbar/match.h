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
    uintptr_t startWindow=0,bridge=0;
    layout::Box startRect{};
};
struct Anchor {
    layout::Box screen,local;
};
struct NativeStart {
    Bar bar;
    layout::Box screen;
};
struct PointerHit {
    uintptr_t window=0;
    double screenX=0,screenY=0,localX=0,localY=0;
};
struct Evidence {
    uintptr_t window=0;
    std::vector<Anchor> anchors;
    layout::Box host{},island{};
    double scale=1;
    std::optional<layout::Box> start;
    PointerHit hit;
    uintptr_t bridge=0;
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
inline bool sameRect(layout::Box a,layout::Box b,double tolerance) {
    return std::abs(a.x-b.x)<=tolerance && std::abs(a.y-b.y)<=tolerance &&
        sizeMatches(a,b,1,tolerance);
}
// Peer rectangles in Islands may be in root-local DIPs or scaled pixels.
// Neither can identify a monitor, even if a top taskbar covers (0,0).
inline bool localPeer(Anchor const& a,double scale,layout::Box island) {
    const auto r=a.local;
    if (!layout::validSize(r.width,r.height)) return true;
    for (double factor:{1.,scale}) {
        if (sameRect(a.screen,{r.x*factor,r.y*factor,r.width*factor,r.height*factor},1) ||
            sameRect(a.screen,{(r.x+island.x)*factor,(r.y+island.y)*factor,
                r.width*factor,r.height*factor},1)) return true;
    }
    return false;
}
// UI Automation starts at each HWND. Compare against the local XAML layout
// in pixels. A missing measurement on a competing bar cannot break a tie.
inline Match nativeStartMatch(std::vector<Bar> const& bars,Evidence const& e,
                              std::vector<NativeStart> const& starts,bool direct=false) {
    if (!e.start || (!direct && starts.empty())) return {};
    const Bar* only=nullptr;
    for (auto const& b:bars) {
        if (!sizeMatches(b.client,e.host,e.scale,1)) continue;
        layout::Box screen=b.startRect;
        if (direct) {
            if (!b.startWindow) return {};
        } else {
            auto it=std::find_if(starts.begin(),starts.end(),[&](auto const& item){
                return sameBar(b,item.bar) && sameRect(b.client,item.bar.client,0);
            });
            if (it==starts.end()) return {};
            screen=it->screen;
        }
        if (!centerInside(screen,b.client)) return {};
        auto expected=*e.start;
        expected={b.client.x+expected.x*e.scale,b.client.y+expected.y*e.scale,
                  expected.width*e.scale,expected.height*e.scale};
        if (!sameRect(screen,expected,2)) continue;
        if (only) return {};
        only=&b;
    }
    if (only) return {*only,direct?L"start-hwnd":L"native-start"};
    return {};
}
inline Match pointerMatch(std::vector<Bar> const& bars,Evidence const& e) {
    auto const& h=e.hit;
    if (!h.window || h.localX<0 || h.localY<0 ||
        h.localX>=e.host.width || h.localY>=e.host.height) return {};
    for (auto const& b:bars) {
        auto c=b.client;
        if (b.window==h.window && sizeMatches(c,e.host,e.scale,1) &&
            h.screenX>=c.x && h.screenX<c.x+c.width && h.screenY>=c.y && h.screenY<c.y+c.height &&
            std::abs(c.x+h.localX*e.scale-h.screenX)<=3 &&
            std::abs(c.y+h.localY*e.scale-h.screenY)<=3) return {b,L"pointer-hwnd"};
    }
    return {};
}
inline Match identify(std::vector<Bar> const& bars,Evidence const& e,
                      std::optional<Bar> const& previous={}) {
    for (auto const& b:bars) if (e.window && e.window==b.window)
        return {b,b.bridge && b.bridge==e.bridge?L"bridge-hwnd":L"island-hwnd"};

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

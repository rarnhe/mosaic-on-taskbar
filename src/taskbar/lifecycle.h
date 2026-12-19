#pragma once
#include "region.h"

namespace taskbar {
struct Bar {
    uintptr_t window=0,monitor=0;
    layout::Box client{};
    bool primary=false;
    unsigned index=0,thread=0,process=0;
    uintptr_t startWindow=0,bridge=0;
    layout::Box startRect{};
    bool concealed=false;
    bool sameOwner(const Bar& other) const {
        return window==other.window && monitor==other.monitor && process==other.process &&
            thread==other.thread && primary==other.primary;
    }
    // Reordering monitors changes only the slot index. Stale UIA measurements
    // must not follow a recycled HWND, a new bridge or a moving Start button.
    bool sameLayout(const Bar& other) const {
        return sameOwner(other) && concealed==other.concealed && client==other.client && startWindow==other.startWindow &&
            startRect==other.startRect && bridge==other.bridge;
    }
};
inline bool centerInside(layout::Box r,layout::Box box) {
    const double x=r.x+r.width/2,y=r.y+r.height/2;
    return layout::validSize(r.width,r.height) &&
        x>=box.x && x<box.x+box.width && y>=box.y && y<box.y+box.height;
}

inline bool concealedEdge(layout::Box bar,layout::Box monitor) {
    auto visible=layout::intersect(bar,monitor);
    return !visible || (bar.width>bar.height?visible->height:visible->width)<=3;
}
struct Controls {
    layout::Box start{},list{};
    std::vector<layout::Box> occupied;
    bool hasButtons=false;
};

// Project physical boundaries into the child's DIPs. On secondary taskbars
// a legacy task list can span the entire remaining width. Use individual
// accessible buttons in that case, and the reflected group while centering.
inline std::vector<Section> nativeSections(Bar const& b,double scale,bool centered,
                                          Controls const& controls) {
    if (b.concealed || !layout::positive(scale)) return {};
    const bool up=b.client.height>b.client.width;
    auto local=[&](layout::Box r){return fromScreen(r,b.client.x,b.client.y,scale);};
    auto box=local(b.client);
    auto flow=layout::flow(box,up);
    auto start=centerInside(controls.start,b.client)?controls.start:b.startRect;
    const bool hasStart=centerInside(start,b.client);
    auto head=layout::flow(local(start),up);
    const bool hasList=centerInside(controls.list,b.client);
    auto list=layout::flow(local(controls.list),up);
    const bool placeholder=hasList && list.x+list.width>=flow.width-1 && list.width>flow.width/2;
    if (centered && hasStart && head.x<1) return {}; // not arranged yet
    std::vector<layout::Box> group;
    std::optional<layout::Box> leading;
    if (hasStart) {
        leading=local(start);
        const double end=centered?(std::max)(head.x+head.width,flow.width-head.x):head.x+head.width;
        group.push_back(layout::flow({head.x,0,end-head.x,flow.height},up));
    }
    if (hasList && !(placeholder && (controls.hasButtons || (centered && hasStart))))
        group.push_back(local(controls.list));
    // Without either native anchor, wait for a reliable control snapshot.
    if (group.empty() && !controls.hasButtons) return {};
    auto occupied=group;
    for (auto r:controls.occupied) if (centerInside(r,b.client)) occupied.push_back(local(r));
    auto space=subtract(box,occupied,up);
    std::vector<Section> result;
    for (auto gap:slotsFor(space,flow,group,up,centered,leading)) {
        auto left=std::ceil(gap.first*scale-1e-6),right=std::floor(gap.last*scale+1e-6);
        result.push_back({left/scale,0,(std::max)(0.,right-left)/scale,flow.height,scale,up});
    }
    return result;
}
}

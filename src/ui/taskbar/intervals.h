#pragma once
#include "../watcher/layout_policy.h"
#include <vector>

namespace taskbar {
struct Interval {
    double first,last;
    double length() const {return last-first;}
    bool operator==(Interval const&) const = default;
};
struct Space {
    std::vector<Interval> occupied,available;
    std::optional<Interval> widest() const {
        if (available.empty()) return {};
        return *std::max_element(available.begin(),available.end(),[](auto a,auto b){return a.length()<b.length();});
    }
};
// Work in host DIPs. Round inward only when producing drawable physical pixels.
inline Space subtract(layout::Box host,std::vector<layout::Box> const& controls,bool vertical) {
    Space result;
    const auto t=layout::flow(host,vertical);
    if (!layout::validSize(t.width,t.height)) return {};
    std::vector<Interval> input;
    for (auto box:controls) {
        if (!layout::validSize(box.width,box.height) || !std::isfinite(box.x) || !std::isfinite(box.y)) return {};
        if (auto cut=layout::intersect(host,box)) {
            auto b=layout::flow(*cut,vertical);
            input.push_back({b.x,b.x+b.width});
        }
    }
    std::sort(input.begin(),input.end(),[](auto a,auto b){return a.first<b.first;});
    double cursor=t.x;
    for (auto i:input) {
        if (cursor<i.first) result.available.push_back({cursor,i.first});
        if (!result.occupied.empty() && i.first<=cursor)
            result.occupied.back().last=(std::max)(cursor,i.last);
        else result.occupied.push_back(i);
        cursor=(std::max)(cursor,i.last);
    }
    if (cursor<t.x+t.width) result.available.push_back({cursor,t.x+t.width});
    return result;
}
inline layout::Box fromScreen(layout::Box screen,double originX,double originY,double scale) {
    return {(screen.x-originX)/scale,(screen.y-originY)/scale,screen.width/scale,screen.height/scale};
}
}

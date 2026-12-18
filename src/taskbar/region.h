#pragma once
#include <optional>
#include "intervals.h"
#include "../mosaic/sampling.h"
#include <chrono>
#include <numeric>
#include <utility>

namespace taskbar {
// Physical desktop origin orders taskbars. All other coordinates below are
// local to a clipped taskbar host. Never pass XAML objects across apartments.
using Origin=std::pair<long,long>;
struct Section {
    double along,cross,length,thickness,scale;
    bool vertical;
    bool operator==(Section const&) const = default;
    layout::Box box() const {return layout::flow({along,cross,length,thickness},vertical);}
    unsigned rows() const {return mosaic::gridRows(std::floor(thickness*scale+1e-6));}
    unsigned columns() const {
        if (!rows()) return 0;
        // A final dot needs two pixels; no trailing separator at a clip.
        return static_cast<unsigned>(std::floor((length*scale+mosaic::pitch-mosaic::dot+1e-6)/mosaic::pitch));
    }
};
// Group all task buttons into one exclusion envelope. A missing group
// still leaves a structural taskbar with a usable local layout.
inline std::vector<Interval> slotsFor(Space const& space,layout::Box flow,
                                      std::vector<layout::Box> const& group,bool vertical,bool centered,
                                      std::optional<layout::Box> start={}) {
    double first=flow.x+flow.width,last=flow.x;
    for (auto b:group) {
        auto r=layout::flow(b,vertical);
        first=(std::min)(first,r.x);
        last=(std::max)(last,r.x+r.width);
    }
    if (group.empty()) first=last=flow.x+(centered?flow.width/2:0);
    // Auxiliary controls before Start are obstacles, not the leading edge
    // of the centered button group. This also handles a missing widget.
    if (centered && start) first=layout::flow(*start,vertical).x;
    std::vector<Interval> slots(centered?2:1,Interval{0,0});
    auto keep=[](Interval& best,Interval gap) {
        if (gap.length()>best.length()) best=gap;
    };
    for (auto gap:space.available) {
        if (centered) keep(slots.front(),{gap.first,(std::min)(gap.last,first)});
        keep(slots.back(),{(std::max)(gap.first,last),gap.last});
    }
    return slots;
}
// Order the monitors with native taskbars, independent of dispatcher timing.
// Group by vertical overlap with the topmost remaining screen. A portrait
// monitor may start well above a landscape neighbor in the same row.
inline std::vector<size_t> readingOrder(std::vector<layout::Box> const& monitors) {
    std::vector<size_t> order(monitors.size());
    std::iota(order.begin(),order.end(),size_t{0});
    auto top=[&](size_t i,size_t j) {
        const auto& a=monitors[i];const auto& b=monitors[j];
        return a.y==b.y?a.x<b.x:a.y<b.y;
    };
    std::sort(order.begin(),order.end(),top);
    for (auto begin=order.begin();begin!=order.end();) {
        const auto ref=monitors[*begin];
        auto end=std::stable_partition(begin,order.end(),[&](size_t i) {
            const auto b=monitors[i];
            double overlap=(std::min)(ref.y+ref.height,b.y+b.height)-b.y;
            return overlap*2>=(std::min)(ref.height,b.height);
        });
        std::sort(begin,end,[&](size_t i,size_t j){
            return monitors[i].x==monitors[j].x?top(i,j):monitors[i].x<monitors[j].x;
        });
        begin=end;
    }
    return order;
}
inline unsigned firstRegion(unsigned index,bool centered) {return 1+index*(centered?2:1);}
}

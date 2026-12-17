#pragma once
#include <optional>
#include "intervals.h"
#include "../mosaic/sampling.h"
#include <chrono>
#include <mutex>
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
                                      std::vector<layout::Box> const& group,bool vertical,bool centered) {
    double first=flow.x+flow.width,last=flow.x;
    for (auto b:group) {
        auto r=layout::flow(b,vertical);
        first=(std::min)(first,r.x);
        last=(std::max)(last,r.x+r.width);
    }
    if (group.empty()) first=last=flow.x+(centered?flow.width/2:0);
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
struct Route {
    uint64_t request;
    Origin monitor;
    unsigned number,seed;
    bool fallback;
    unsigned expected=0;
};
struct Choice {
    unsigned first=0,selected=0;
};
// Only value snapshots cross dispatchers. The selected owner and side survive
// resizing, temporary occlusion and renumbering of preceding taskbars.
class Registry {
    struct Bar {
        const void* owner;
        std::optional<Origin> origin;
        std::vector<bool> usable;
        uint64_t measuredFor=0;
        unsigned first=0;
    };
    std::vector<Bar> bars;
    std::mutex mutex;
    const void* selected=nullptr;
    unsigned side=0;
    uint64_t current=0;
    std::optional<Origin> boundOrigin;
public:
    void remove(const void* key) {
        std::lock_guard lock(mutex);
        std::erase_if(bars,[&](auto const& b){return b.owner==key;});
        if (bars.empty()) {current=0;boundOrigin.reset();}
        if (selected==key) selected=nullptr;
    }
    Choice publish(const void* key,std::optional<Origin> origin,std::vector<bool> usable,Route route) {
        std::lock_guard lock(mutex);
        auto it=std::find_if(bars.begin(),bars.end(),[&](auto const& b){return b.owner==key;});
        if (it==bars.end()) bars.push_back({key,origin,std::move(usable),route.request});
        else {
            if (origin) it->origin=origin;
            if (selected==key && usable.size()!=it->usable.size()) {
                selected=nullptr;boundOrigin.reset();
            }
            it->usable=std::move(usable);
            it->measuredFor=route.request;
        }
        std::stable_sort(bars.begin(),bars.end(),[](auto const& a,auto const& b){
            if (!a.origin || !b.origin) return bool(a.origin)>bool(b.origin);
            return *a.origin<*b.origin;
        });
        unsigned next=1;
        Choice result;
        for (auto& b:bars) {
            b.first=next;
            if (b.owner==key) result.first=next;
            next+=static_cast<unsigned>(b.usable.size());
        }
        if (route.request<current) return result;
        if (route.request!=current) {
            current=route.request;selected=nullptr;boundOrigin.reset();
        }
        if (!selected) {
            if (route.number) {
                // During cold start a right-hand bar may publish before the
                // left-hand bar. Do not bind against temporary numbering.
                if (!route.fallback && (bars.size()<route.expected ||
                    (route.expected>1 && !bars.back().origin))) return result;
                for (auto const& b:bars) {
                    if (boundOrigin) {
                        if (b.origin!=boundOrigin || side>=b.usable.size()) continue;
                    } else {
                        if (route.number<b.first || route.number-b.first>=b.usable.size()) continue;
                        side=route.number-b.first;
                    }
                    if (b.measuredFor==current && b.usable[side]) {selected=b.owner;boundOrigin=b.origin;}
                    break;
                }
            } else {
                // Wait for the requested screen during discovery before falling back.
                int best=4;
                for (auto const& b:bars) {
                    const int rank=b.origin==route.monitor?0:b.origin==Origin{}?1:b.origin?2:3;
                    if (rank>=best || (rank && !route.fallback)) continue;
                    // Normal and Mosaic have different minimum dimensions.
                    // Never use the preceding request's availability mask.
                    if (b.measuredFor!=current) continue;
                    std::vector<unsigned> candidates;
                    for (unsigned i=0;i<b.usable.size();++i) if (b.usable[i]) candidates.push_back(i);
                    if (candidates.empty()) continue;
                    best=rank;selected=b.owner;side=candidates[route.seed%candidates.size()];
                }
            }
        }
        if (selected==key) result.selected=result.first+side;
        return result;
    }
};
inline Registry regions;
}

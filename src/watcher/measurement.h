#pragma once
#include "coordinates.h"

namespace taskbar {
struct Measurement {
    std::optional<Bar> binding;
    Space space;
    std::vector<Section> pending;
    unsigned samples=0;
    bool vertical=false;
    void clear() { *this={}; }
    bool prepare(Grid const& host,Surface const& view,bool centered) {
        if (view.identity.bar && binding && !sameBar(*binding,*view.identity.bar)) clear();
        if (view.barCount) binding=view.identity.bar;
        space={};
        auto wait=[&](){
            if (samples<4) {samples=0;pending.clear();}
            return false;
        };
        if (!host || !watcher::visible(host) || !layout::validSize(view.client.width,view.client.height))
            return wait();
        if (!view.native.complete) return wait();
        if (!view.native.ready()) return wait();
        auto clipped=watcher::finishRegion(host,view.client);
        if (!clipped) return wait();
        auto box=clipped->area;
        vertical=view.client.height>view.client.width;
        space=subtract(box,view.native.boxes,vertical);
        std::vector<Section> areas;
        for (auto gap:slotsFor(space,layout::flow(box,vertical),view.native.group,vertical,centered,view.native.startBox)) {
            areas.push_back({});
            if (gap.length()<=0) continue;
            auto selected=layout::flow(box,vertical);
            selected.x=gap.first;selected.width=gap.length();
            if (auto r=watcher::finishRegion(host,layout::flow(selected,vertical))) {
                auto b=layout::flow(r->area,vertical);
                areas.back()={b.x,b.y,b.width,b.height,r->scale,vertical};
            }
        }
        if (samples<4) {
            if (pending!=areas) {pending=areas;samples=0;}
            if (++samples<4) {return false;}
        }
        pending=std::move(areas);
        return true;
    }
};
}

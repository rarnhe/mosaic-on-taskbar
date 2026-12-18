#pragma once
#include "coordinates.h"
#include "../composition/screen.h"

namespace taskbar {
// Only native taskbar layout is read. The hand-in visual owns all rendering.
// Keep separate screens and cached geometry across temporary occlusion.
struct HostLayout {
    std::optional<Bar> binding;
    taskbar_visual::Host layer;
    std::array<std::unique_ptr<taskbar_visual::Screen>,2> screens;
    Space space;
    std::vector<Section> pending;
    unsigned first=0,visibleMask=0;
    unsigned samples=0;
    bool vertical=false;
    const wchar_t* status=L"idle";
    using Clock=std::chrono::steady_clock;
    HostLayout()=default;
    HostLayout(HostLayout const&)=delete;
    HostLayout& operator=(HostLayout const&)=delete;
    ~HostLayout() noexcept {try {clear();} catch (...) {}}
    void hide() {
        layer.hide();
        visibleMask=0;
        for (auto& screen:screens) if (screen) screen->hide();
    }
    void clear() {
        first=0;hide();screens={};layer.detach();binding.reset();space={};pending.clear();
        samples=0;
    }
    bool prepare(Grid const& host,Surface const& view,bool centered,bool observeOnly=false) {
        if (view.identity.bar && binding && !sameBar(*binding,*view.identity.bar)) clear();
        if (view.barCount) binding=view.identity.bar;
        space={};
        auto wait=[&](const wchar_t* why){
            if (samples<4) {samples=0;pending.clear();}
            hide();status=why;return false;
        };
        if (!host || !watcher::visible(host) || !layout::validSize(view.client.width,view.client.height))
            return wait(L"host not laid out");
        if (!view.native.complete) return wait(L"native scan truncated");
        if (!view.native.ready()) return wait(L"waiting for taskbar controls");
        auto previous=layer.element();
        if (!observeOnly && !layer.ensure(host)) return wait(L"another overlay present");
        if (previous!=layer.element()) {
            screens={};samples=0;pending.clear();
        }
        auto clipped=watcher::finishRegion(host,view.client);
        if (!clipped) return wait(L"host clipped");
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
            if (++samples<4) {hide();status=L"measuring initial intervals";return false;}
        }
        pending=std::move(areas);
        return true;
    }
    bool render(Grid const& host,Surface const& view,taskbar_ipc::Frame const& frame,bool centered) {
        if (!prepare(host,view,centered)) return false;
        first=0;
        if (view.identity.bar) first=firstRegion(view.identity.bar->index,centered);
        else if (view.map) first=firstRegion(view.map->index,centered);
        else if (view.barCount<=1) first=1;
        if (!first) {
            hide();status=L"waiting for physical taskbar identity";return false;
        }
        auto root=layer.element();
        const bool light=host.ActualTheme()==ElementTheme::Light;
        return draw(root,light,frame);
    }
    bool draw(winrt::Windows::UI::Composition::ContainerVisual const& root,bool light,
              taskbar_ipc::Frame const& frame) {
        const auto seed=static_cast<unsigned>(frame.epoch.time_since_epoch().count()) ^
                        static_cast<unsigned>(frame.request);
        visibleMask=0;
        for (unsigned i=0;i<screens.size();++i) {
            auto& screen=screens[i];
            const auto& value=frame.at(first+i);
            if (i>=pending.size() || value.empty() || pending[i].length<=0) {
                if (screen) screen->hide();
                continue;
            }
            if (!screen) screen=std::make_unique<taskbar_visual::Screen>(root);
            if (screen->draw(pending[i],value,light,frame.epoch,mosaic::mix(seed+first+i)))
                visibleMask|=1u<<i;
        }
        root.Opacity(visibleMask?1:0);
        status=visibleMask?L"regions displayed":L"no drawable content";
        return visibleMask!=0;
    }
};
}

#include "desktop.h"

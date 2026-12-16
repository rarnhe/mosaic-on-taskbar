#pragma once
#include "coordinates.h"
#include "../composition/screen.h"

namespace taskbar {
// Only native taskbar layout is read. The hand-in visual owns all rendering.
// Retain the screens during temporary geometry loss; reclip measured free
// intervals immediately after the first stable mount.
struct TaskbarState {
    HWND hwnd{};
    taskbar_visual::Host layer;
    std::vector<std::unique_ptr<taskbar_visual::Screen>> screens;
    Space space;
    std::vector<Section> pending;
    Plan plan;
    unsigned samples=0;
    bool vertical=false;
    const wchar_t* status=L"idle";
    using Clock=Band::Clock;
    Clock::time_point localEpoch{};
    std::optional<taskbar_ipc::Display> content;
    TaskbarState()=default;
    TaskbarState(TaskbarState const&)=delete;
    TaskbarState& operator=(TaskbarState const&)=delete;
    ~TaskbarState() noexcept {try {clear();} catch (...) {}}
    void hide() {
        layer.hide();
        for (auto& s:screens) s->hide();
        band.remove(this);plan={};
    }
    void clear() {
        hide();screens.clear();layer.detach();hwnd=nullptr;space={};pending.clear();
        samples=0;content.reset();localEpoch={};
    }
    bool render(Grid const& host,Surface const& view,taskbar_ipc::Display value,double,
                Clock::time_point epoch={}) {
        if (value.empty()) {clear();status=L"no text";return false;}
        if (view.map) {
            if (hwnd && hwnd!=view.map->hwnd) clear();
            hwnd=view.map->hwnd;
        }
        if (value.mode==taskbar_ipc::Mode::nativeText) value.mode=taskbar_ipc::Mode::normal;
        if (!content || *content!=value) {content=value;localEpoch=Clock::now();}
        if (epoch==Clock::time_point{}) epoch=localEpoch;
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
        if (!layer.ensure(host)) return wait(L"another overlay present");
        if (previous!=layer.element()) {
            screens.clear();samples=0;pending.clear();band.remove(this);
        }
        auto clipped=watcher::finishRegion(host,view.client);
        if (!clipped) return wait(L"host clipped");
        auto box=clipped->area;
        vertical=view.client.height>view.client.width;
        space=subtract(box,view.native.boxes,vertical);
        std::vector<Section> areas;
        for (auto const& gap:space.available) {
            auto selected=layout::flow(box,vertical);
            selected.x=gap.first;selected.width=gap.length();
            if (auto r=watcher::finishRegion(host,layout::flow(selected,vertical))) {
                auto b=layout::flow(r->area,vertical);
                areas.push_back({b.x,b.y,b.width,b.height,r->scale,vertical});
            }
        }
        if (areas.empty()) return wait(L"no free interval");
        if (samples<4) {
            if (pending!=areas) {pending=areas;samples=0;}
            if (++samples<4) {hide();status=L"measuring initial intervals";return false;}
        }
        pending=std::move(areas);
        plan=band.publish(this,view.origin(),pending);
        if (plan.local.empty()) return wait(L"duplicate taskbar host");
        auto root=layer.element();
        while (screens.size()<plan.local.size())
            screens.push_back(std::make_unique<taskbar_visual::Screen>(root));
        // Keep surplus screens hidden rather than dropping their cached shape
        // and epoch during a task button's temporary layout expansion.
        bool shown=false;
        const bool light=host.ActualTheme()==ElementTheme::Light;
        for (size_t i=0;i<screens.size();++i) {
            if (i>=plan.local.size()) {screens[i]->hide();continue;}
            shown|=screens[i]->draw(plan.local[i],plan,value,light,epoch);
        }
        if (root.Opacity()!=(shown?1:0)) root.Opacity(shown?1:0);
        status=shown?L"composition band displayed":L"waiting for drawable intervals";
        return shown;
    }
};
}

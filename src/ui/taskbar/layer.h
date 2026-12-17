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
    std::unique_ptr<taskbar_visual::Screen> screen;
    Space space;
    std::vector<Section> pending;
    Choice choice{};
    unsigned samples=0;
    bool vertical=false;
    const wchar_t* status=L"idle";
    using Clock=std::chrono::steady_clock;
    TaskbarState()=default;
    TaskbarState(TaskbarState const&)=delete;
    TaskbarState& operator=(TaskbarState const&)=delete;
    ~TaskbarState() noexcept {try {clear();} catch (...) {}}
    void hide() {
        layer.hide();
        if (screen) screen->hide();
    }
    void clear() {
        regions.remove(this);choice={};hide();screen.reset();layer.detach();hwnd=nullptr;space={};pending.clear();
        samples=0;
    }
    bool prepare(Grid const& host,Surface const& view,bool centered) {
        if (view.map) {
            if (hwnd && hwnd!=view.map->hwnd) clear();
            hwnd=view.map->hwnd;
        }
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
            screen.reset();samples=0;pending.clear();
        }
        auto clipped=watcher::finishRegion(host,view.client);
        if (!clipped) return wait(L"host clipped");
        auto box=clipped->area;
        vertical=view.client.height>view.client.width;
        space=subtract(box,view.native.boxes,vertical);
        std::vector<Section> areas;
        for (auto gap:slotsFor(space,layout::flow(box,vertical),view.native.group,vertical,centered)) {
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
    bool paint(Grid const& host,Section const& area,taskbar_ipc::Display const& value,
               Clock::time_point epoch,unsigned seed) {
        auto root=layer.element();
        if (!screen) screen=std::make_unique<taskbar_visual::Screen>(root);
        const bool shown=screen->draw(area,value,host.ActualTheme()==ElementTheme::Light,epoch,seed);
        root.Opacity(shown?1:0);
        status=shown?L"region displayed":L"waiting for drawable region";
        return shown;
    }
    bool render(Grid const& host,Surface const& view,taskbar_ipc::Frame const& frame,bool centered) {
        const bool ready=prepare(host,view,centered);
        const auto& value=frame.content;
        std::vector<bool> usable(centered?2:1,false);
        if (ready) for (size_t i=0;i<pending.size();++i) {
            auto const& a=pending[i];
            usable[i]=value.mode==taskbar_ipc::Mode::mosaic?a.columns()>0:a.length>=1;
        }
        const auto& target=frame.target;
        const auto seed=mosaic::mix(static_cast<unsigned>(frame.epoch.time_since_epoch().count()) ^
                                    static_cast<unsigned>(frame.request));
        Route route{frame.request,{target.left,target.top},target.region,seed,
                    Clock::now()-frame.epoch>=std::chrono::milliseconds(800)};
        choice=regions.publish(this,view.map?std::optional<Origin>{view.origin()}:std::nullopt,usable,route);
        if (!ready) return false;
        if (value.empty() || !choice.selected || !usable[choice.selected-choice.first]) {
            hide();
            status=value.empty()?L"idle":choice.selected?L"region occupied":L"region standby";
            return false;
        }
        return paint(host,pending[choice.selected-choice.first],value,frame.epoch,seed);
    }
};
}

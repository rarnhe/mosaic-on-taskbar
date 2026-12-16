#pragma once
#include "coordinates.h"
#include "session.h"
#include "../composition/mosaic.h"
#include "../composition/normal.h"
#include "../shared/display.h"

namespace taskbar {
class Layer {
    winrt::weak_ref<Grid> owner;
    Canvas canvas{nullptr};
public:
    void detach() {
        if (canvas) {
            canvas.Opacity(0);
            auto p=watcher::parent(canvas);
            Panel host=owner.get();
            if (p) host=p.try_as<Panel>();
            if (p && !host) throw winrt::hresult_error(E_UNEXPECTED,L"Unsupported gap overlay parent");
            uint32_t i{};
            if (host && host.Children().IndexOf(canvas,i)) host.Children().RemoveAt(i);
        }
        canvas=nullptr;owner={};
    }
    bool ensure(Grid const& host) {
        uint32_t i{};
        if (canvas && owner.get()==host && host.Children().IndexOf(canvas,i)) return true;
        detach();
        for (auto const& child:host.Children())
            if (auto e=child.try_as<FrameworkElement>();e && e.Name()==layerName) return false;
        canvas=Canvas{};
        owner=winrt::make_weak(host);
        canvas.Name(layerName);
        canvas.HorizontalAlignment(HorizontalAlignment::Stretch);
        canvas.VerticalAlignment(VerticalAlignment::Stretch);
        canvas.IsHitTestVisible(false);
        canvas.Opacity(0);
        Canvas::SetZIndex(canvas,100);
        // Canvas does not contribute its children's desired size to Grid.
        // Span the existing cells without modifying any system definitions.
        Grid::SetRowSpan(canvas,(std::max)(1,static_cast<int>(host.RowDefinitions().Size())));
        Grid::SetColumnSpan(canvas,(std::max)(1,static_cast<int>(host.ColumnDefinitions().Size())));
        host.Children().Append(canvas);
        return true;
    }
    Canvas element() const { return canvas; }
};

struct TaskbarState {
    HWND hwnd{};
    Layer layer;
    std::vector<display::Screen> screens;
    Space space;
    std::vector<Section> pending;
    Plan plan;
    unsigned samples=0;
    bool vertical=false;
    const wchar_t* status=L"idle";
    void hide() {
        samples=0;
        pending.clear();band.remove(this);plan={};
        if (auto canvas=layer.element()) canvas.Opacity(0);
        for (auto& screen:screens) screen.hide();
    }
    void discard() {
        for (auto& screen:screens) screen.remove();
        screens.clear();
    }
    void clear() {
        hide();discard();layer.detach();hwnd=nullptr;space={};
    }
    bool render(Grid const& host,Surface const& view,weather_ipc::Display value,double dt,
                Band::Clock::time_point epoch={}) {
        if (value.empty()) {clear();status=L"no text";return false;}
        if (view.map) {
            if (hwnd && hwnd!=view.map->hwnd) clear();
            hwnd=view.map->hwnd;
        }
        const auto& native=view.native;
        const auto client=view.client;
        space={};
        auto wait=[&](const wchar_t* why) {hide();status=why;return false;};
        if (!layout::validSize(client.width,client.height)) return wait(L"host not laid out");
        if (!native.complete) return wait(L"native scan truncated");
        if (!native.ready()) return wait(L"waiting for taskbar controls");
        if (!layer.ensure(host)) return wait(L"another overlay present");
        auto canvas=layer.element();
        auto mount=watcher::bounds(canvas,host);
        auto usable=layout::intersect(mount,client);
        if (!usable) return wait(L"waiting for canvas layout");
        auto clipped=watcher::finishRegion(canvas,layout::Box{usable->x-mount.x,usable->y-mount.y,usable->width,usable->height});
        if (!clipped) return wait(L"canvas clipped");
        auto box=clipped->area;
        box.x+=mount.x;box.y+=mount.y;
        const bool up=client.height>client.width;
        space=subtract(box,native.boxes,up);
        std::vector<Section> areas;
        for (auto const& gap:space.available) {
            auto selected=layout::flow(box,up);
            selected.x=gap.first;selected.width=gap.length();
            selected=layout::flow(selected,up);
            selected.x-=mount.x;selected.y-=mount.y;
            if (auto r=watcher::finishRegion(canvas,selected)) {
                auto b=layout::flow(r->area,up);
                areas.push_back({b.x,b.y,b.width,b.height,r->scale,up});
            }
        }
        if (areas.empty()) return wait(L"no free interval");
        if (pending!=areas) {
            hide();
            discard();
            pending=std::move(areas);vertical=up;
        }
        if (samples<4 && ++samples<4) {status=L"measuring stable intervals";return false;}
        plan=band.publish(this,view.origin(),pending);
        if (plan.local.empty()) return wait(L"duplicate taskbar host");
        if (value.mode==weather_ipc::Mode::nativeText) value.mode=weather_ipc::Mode::normal;
        screens.resize(plan.local.size());
        bool shown=false;
        status=L"waiting for drawable intervals";
        for (size_t i=0;i<screens.size();++i) {
            auto& screen=screens[i];
            const auto& slice=plan.local[i];
            auto area=slice.area;
            watcher::Region region{canvas,area.box(),area.scale,true,true,up};
            region.epoch=epoch;region.mixedAxes=plan.mixedAxes;
            region.offset=slice.offset;
            region.total=plan.length;
            if (value.mode==weather_ipc::Mode::mosaic) {
                const unsigned count=area.columns();
                if (!count) {screen.remove();continue;}
                region.offset=plan.dotOffset(slice)*mosaic::pitch/area.scale;
                region.dotRows=area.rows();
                if (plan.squareDots()) {
                    region.referenceRows=plan.rows;
                    region.total=plan.cells*(area.rows()+1)*mosaic::pitch/area.scale;
                } else region.total=mosaic::extent(plan.columns)/area.scale;
                area.length=mosaic::extent(count)/area.scale;
                region.area=area.box();
            }
            const bool ready=screen.draw(region,host,value,dt);
            if (!shown || ready) status=screen.status();
            shown|=ready;
        }
        if (canvas.Opacity()!=(shown?1:0)) canvas.Opacity(shown?1:0);
        return shown;
    }
};
}

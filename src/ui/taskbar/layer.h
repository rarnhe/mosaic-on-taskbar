#pragma once
#include "coordinates.h"
#include "session.h"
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
    display::Screen screen;
    Space space;
    std::optional<layout::Box> pending;
    unsigned samples=0;
    bool vertical=false;
    const wchar_t* status=L"idle";
    void hide() {
        samples=0;
        pending.reset();
        if (auto canvas=layer.element()) canvas.Opacity(0);
        screen.hide();
    }
    void clear() {
        hide();screen.remove();layer.detach();hwnd=nullptr;space={};
    }
    bool render(Grid const& host,Surface const& view,weather_ipc::Display value,double dt) {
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
        auto best=space.widest();
        if (!best) return wait(L"no free interval");
        auto selected=layout::flow(box,up);
        selected.x=best->first;selected.width=best->length();
        selected=layout::flow(selected,up);
        selected.x-=mount.x;selected.y-=mount.y;
        auto region=watcher::finishRegion(canvas,selected);
        if (!region) return wait(L"interval clipped");
        const auto b=region->area;
        if (!pending || vertical!=up || pending->x!=b.x || pending->y!=b.y ||
            pending->width!=b.width || pending->height!=b.height) {
            // The old viewports carry clips, dimensions and animation state
            // from the previous interval. Retain the overlay, then create new
            // peers only once the new geometry has settled.
            hide();
            if (!screen.elements().empty()) screen.remove();
            pending=b;vertical=up;
        }
        if (samples<4 && ++samples<4) {status=L"measuring stable interval";return false;}
        region->sharedOverlay=true;region->taskbarHost=true;region->vertical=up;
        if (value.mode==weather_ipc::Mode::nativeText) value.mode=weather_ipc::Mode::normal;
        const bool shown=screen.draw(*region,host,value,dt);
        status=screen.status();
        if (canvas.Opacity()!=(shown?1:0)) canvas.Opacity(shown?1:0);
        return shown;
    }
};
}

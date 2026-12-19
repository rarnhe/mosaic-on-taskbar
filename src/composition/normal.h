#pragma once
#include "../geometry/outline.h"
#include "../interface/transport.h"
#include <memory>

namespace taskbar_visual {
struct NormalRaster {
    std::wstring text;
    bool title,up,mixed;
    outline::Plan plan;
};
inline std::shared_ptr<const NormalRaster> normalRaster(std::wstring_view text,bool title,bool up,bool mixed) {
    // Separate title/message slots; share the immutable native outline across
    // intervals on this dispatcher. Composition objects stay per compositor.
    static thread_local std::weak_ptr<const NormalRaster> last[2];
    auto& slot=last[title?0:1];
    auto raster=slot.lock();
    if (!raster || raster->text!=text || raster->up!=up || raster->mixed!=mixed) {
        raster=std::make_shared<NormalRaster>(NormalRaster{std::wstring(text),title,up,mixed,
            outline::build(text,title,up,mixed)});
        slot=raster;
    }
    return raster;
}
inline winrt::Windows::UI::Color textColor(bool title,bool light) {
    const uint8_t v=light?0:255;
    return {static_cast<uint8_t>(title?255:179),v,v,v};
}
class NormalRow {
    comp::ShapeVisual visual{nullptr};
    struct Layer {comp::CompositionPathGeometry geometry;comp::CompositionColorBrush brush;};
    std::vector<Layer> layers;
    comp::CompositionColorBrush brush{nullptr};
    std::shared_ptr<const NormalRaster> raster;
    void populate(comp::ShapeVisual const& target) const {
        if (!raster) {target.Opacity(0);return;}
        auto const& plan=raster->plan;
        for (auto const& layer:layers) {
            auto shape=target.Compositor().CreateSpriteShape(layer.geometry);
            shape.FillBrush(layer.brush);shape.Offset({plan.x,plan.y});
            target.Shapes().Append(shape);
        }
        target.Size({plan.width,plan.height});
        target.Opacity(1);
    }
public:
    explicit NormalRow(comp::Compositor const& compositor)
        :visual(compositor.CreateShapeVisual()),brush(compositor.CreateColorBrush({255,255,255,255})) {}
    comp::ShapeVisual element() const {return visual;}
    std::shared_ptr<const NormalRaster> data() const {return raster;}
    float width() const {return raster?raster->plan.width:0;}
    float height() const {return raster?raster->plan.height:0;}
    comp::ShapeVisual copy() const {
        auto next=visual.Compositor().CreateShapeVisual();
        populate(next);
        return next;
    }
    void clear() {
        visual.Opacity(0);visual.Shapes().Clear();visual.Size({0,0});
        raster.reset();layers.clear();
    }
    void configure(std::wstring_view text,bool title,bool light,bool up,bool mixed,std::shared_ptr<const NormalRaster> prepared={}) {
        if (text.empty()) {if (raster) clear();return;}
        if (brush.Color()!=textColor(title,light)) brush.Color(textColor(title,light));
        if (raster && raster->text==text && raster->title==title && raster->up==up && raster->mixed==mixed) return;
        auto next=prepared?prepared:normalRaster(text,title,up,mixed);
        auto compositor=visual.Compositor();
        std::vector<Layer> nextLayers;
        // Keep plain text batched into one shape. Color outlines are appended
        // in DirectWrite palette order, and shared by the scrolling replica.
        nextLayers.push_back({compositionGeometry(compositor,next->plan.path),brush});
        for (auto const& layer:next->plan.layers) {
            auto fill=brush;
            if (layer.color) {
                auto color=*layer.color;
                if (!title) color.A=static_cast<uint8_t>((unsigned(color.A)*179+127)/255);
                fill=compositor.CreateColorBrush(color);
            }
            nextLayers.push_back({compositionGeometry(compositor,layer.path),fill});
        }
        visual.Shapes().Clear();
        raster=std::move(next);layers=std::move(nextLayers);
        populate(visual);
    }
};
class NormalVisual {
    comp::ContainerVisual root{nullptr};
public:
    NormalRow title,message;
    explicit NormalVisual(comp::Compositor const& compositor)
        :root(compositor.CreateContainerVisual()),title(compositor),message(compositor) {
        root.Children().InsertAtTop(title.element());
        root.Children().InsertAtTop(message.element());
    }
    comp::ContainerVisual element() const {return root;}
    void clear() {
        root.Opacity(0);title.clear();message.clear();root.Size({0,0});
    }
    bool configure(std::wstring_view t,std::wstring_view m,bool light,bool up,bool mixed=false) {
        if (!taskbar_ipc::valid(t) || !taskbar_ipc::valid(m) || (t.empty() && m.empty())) {
            clear();return false;
        }
        title.configure(t,true,light,up,mixed);message.configure(m,false,light,up,mixed);
        root.Size({up?title.width()+message.width():(std::max)(title.width(),message.width()),
                   up?(std::max)(title.height(),message.height()):title.height()+message.height()});
        message.element().Offset(up?winrt::Windows::Foundation::Numerics::float3{title.width(),0,0}:
                                    winrt::Windows::Foundation::Numerics::float3{0,title.height(),0});
        root.Opacity(1);
        return true;
    }
};
}

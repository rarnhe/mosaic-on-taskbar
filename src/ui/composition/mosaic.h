#pragma once
#include "../geometry/dots.h"

namespace taskbar_visual {
class MosaicVisual {
    comp::ShapeVisual visual{nullptr};
    comp::CompositionSpriteShape shape{nullptr};
    comp::CompositionColorBrush brush{nullptr};
    std::shared_ptr<const mosaic::Raster> raster;
    double cachedScale=0;
    bool cachedVertical=false;
public:
    explicit MosaicVisual(comp::Compositor const& compositor) {
        visual=compositor.CreateShapeVisual();
        brush=compositor.CreateColorBrush({255,255,255,255});
    }
    comp::ShapeVisual element() const {return visual;}
    comp::ShapeVisual copy() const {
        auto next=visual.Compositor().CreateShapeVisual();
        if (shape) {
            auto duplicate=visual.Compositor().CreateSpriteShape(shape.Geometry());
            duplicate.FillBrush(brush);
            next.Shapes().Append(duplicate);
            next.Size(visual.Size());
        }
        return next;
    }
    comp::CompositionSpriteShape identity() const {return shape;}
    size_t columns() const {return raster?raster->data.size():0;}
    double period() const {return cachedScale>0?columns()*mosaic::pitch/cachedScale:0;}
    bool configure(std::wstring const& text,unsigned rows,double scale,bool up,bool square,
                   winrt::Windows::UI::Color color={255,255,255,255}) {
        if (text.empty() || !rows || rows>32 || !std::isfinite(scale) || scale<=0) {
            visual.Opacity(0);
            return false;
        }
        auto next=raster;
        if (!next || next->text!=text || next->rows!=rows || next->vertical!=up || next->square!=square)
            next=mosaic::rasterFor(text,rows,up,square);
        if (next->data.empty()) {visual.Opacity(0);return false;}
        if (next!=raster || cachedScale!=scale || cachedVertical!=up) {
            auto geometry=dotGeometry(next->data,rows,scale,up);
            auto nextShape=visual.Compositor().CreateSpriteShape(compositionGeometry(visual.Compositor(),geometry));
            nextShape.FillBrush(brush);
            visual.Shapes().Clear();
            visual.Shapes().Append(nextShape);
            shape=nextShape;
            raster=std::move(next);
            cachedScale=scale;cachedVertical=up;
        }
        if (brush.Color()!=color) brush.Color(color);
        const float length=static_cast<float>(period());
        const float thickness=static_cast<float>(mosaic::extent(rows)/scale);
        visual.Size(up?winrt::Windows::Foundation::Numerics::float2{thickness,length}:
                       winrt::Windows::Foundation::Numerics::float2{length,thickness});
        visual.Opacity(1);
        return true;
    }
};
}

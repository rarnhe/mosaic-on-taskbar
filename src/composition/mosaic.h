#pragma once
#include "../geometry/dots.h"

namespace taskbar_visual {
class MosaicVisual {
    comp::ShapeVisual visual{nullptr};
    comp::CompositionSpriteShape shape{nullptr};
    comp::CompositionColorBrush brush{nullptr};
    std::shared_ptr<const mosaic::Raster> raster;
    double cachedScale=0;
    bool cachedVertical=false,cachedLight=false;
    unsigned cachedSeed=0;
public:
    explicit MosaicVisual(comp::Compositor const& compositor) {
        visual=compositor.CreateShapeVisual();
        brush=compositor.CreateColorBrush({255,255,255,255});
    }
    comp::ShapeVisual element() const {return visual;}
    comp::ShapeVisual copy() const {
        auto next=visual.Compositor().CreateShapeVisual();
        if (shape) {
            for (auto const& item:visual.Shapes()) {
                auto original=item.as<comp::CompositionSpriteShape>();
                auto duplicate=visual.Compositor().CreateSpriteShape(original.Geometry());
                duplicate.FillBrush(original.FillBrush());
                next.Shapes().Append(duplicate);
            }
            next.Size(visual.Size());
        }
        return next;
    }
    comp::CompositionSpriteShape identity() const {return shape;}
    size_t columns() const {return raster?raster->data.size():0;}
    double period() const {return cachedScale>0?columns()*mosaic::pitch/cachedScale:0;}
    bool configure(std::wstring const& text,unsigned rows,double scale,bool up,bool square,
                   winrt::Windows::UI::Color color={255,255,255,255},unsigned seed=0,bool light=false,
                   std::shared_ptr<const mosaic::Raster> prepared={},
                   std::vector<DotLayer> const* layers=nullptr) {
        if (text.empty() || !rows || rows>32 || !std::isfinite(scale) || scale<=0) {
            visual.Opacity(0);
            return false;
        }
        auto next=prepared?prepared:raster;
        if (!next || next->text!=text || next->rows!=rows || next->vertical!=up || next->square!=square)
            next=mosaic::rasterFor(text,rows,up,square);
        if (next->data.empty()) {visual.Opacity(0);return false;}
        if (next!=raster || cachedScale!=scale || cachedVertical!=up || cachedSeed!=seed || cachedLight!=light) {
            auto compositor=visual.Compositor();
            std::vector<comp::CompositionSpriteShape> shapes;
            std::vector<DotLayer> local;
            if (!layers) {local=dotLayers(*next,scale,up,seed,light);layers=&local;}
            for (auto const& layer:*layers) {
                auto nextShape=compositor.CreateSpriteShape(compositionGeometry(compositor,layer.path));
                auto fill=brush;
                if (layer.color) fill=compositor.CreateColorBrush({255,
                    static_cast<uint8_t>(layer.color>>16),static_cast<uint8_t>(layer.color>>8),
                    static_cast<uint8_t>(layer.color)});
                nextShape.FillBrush(fill);
                shapes.push_back(nextShape);
            }
            visual.Shapes().Clear();
            for (auto const& nextShape:shapes) visual.Shapes().Append(nextShape);
            shape=shapes.front();
            raster=std::move(next);
            cachedScale=scale;cachedVertical=up;cachedSeed=seed;cachedLight=light;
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

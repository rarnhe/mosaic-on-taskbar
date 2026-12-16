#pragma once
#include "geometry.h"
#include "../mosaic/raster.h"

namespace taskbar_visual {
inline winrt::com_ptr<ID2D1PathGeometry> dotGeometry(mosaic::Columns const& data,unsigned rows,double scale,bool vertical) {
    if (!rows || rows>32 || !std::isfinite(scale) || scale<=0) throw winrt::hresult_invalid_argument();
    auto factory=geometryFactory();
    winrt::com_ptr<ID2D1PathGeometry> path;
    winrt::check_hresult(factory->CreatePathGeometry(path.put()));
    winrt::com_ptr<ID2D1GeometrySink> sink;
    winrt::check_hresult(path->Open(sink.put()));
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    const float size=static_cast<float>(mosaic::dot/scale);
    for (size_t x=0;x<data.size();++x) for (unsigned y=0;y<rows;++y) {
        if (!(data[x]&(mosaic::Column{1}<<y))) continue;
        const float along=static_cast<float>(x*mosaic::pitch/scale);
        const float cross=static_cast<float>(y*mosaic::pitch/scale);
        const float l=vertical?cross:along,t=vertical?along:cross;
        sink->BeginFigure({l,t},D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine({l+size,t});
        sink->AddLine({l+size,t+size});
        sink->AddLine({l,t+size});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    winrt::check_hresult(sink->Close());
    return path;
}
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
    size_t columns() const {return raster?raster->data.size():0;}
    double period() const {return cachedScale>0?columns()*mosaic::pitch/cachedScale:0;}
    bool configure(std::wstring const& text,unsigned rows,double scale,bool up,bool square,
                   winrt::Windows::UI::Color color={255,255,255,255}) {
        if (text.empty() || !rows || rows>32 || !std::isfinite(scale) || scale<=0) {
            visual.Opacity(0);
            return false;
        }
        auto next=mosaic::rasterFor(text,rows,up,square);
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

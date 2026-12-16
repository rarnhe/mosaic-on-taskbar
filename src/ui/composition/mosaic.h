#pragma once
#include "host.h"
#include "../mosaic/raster.h"
#include <d2d1.h>
#include <winrt/Windows.Graphics.h>

// Windows SDK supplies this COM interface in windows.graphics.interop.h.
// MinGW distributions do not consistently ship that header. The fallback
// has the exact SDK IID and ABI; no additional runtime dependency.
#if __has_include(<windows.graphics.interop.h>)
#include <windows.graphics.interop.h>
using MosaicGeometryInterop=ABI::Windows::Graphics::IGeometrySource2DInterop;
#else
#if defined(_MSC_VER)
struct __declspec(uuid("0657AF73-53FD-47CF-84FF-C8492D2A80A3")) MosaicGeometryInterop : IUnknown {
#else
struct MosaicGeometryInterop : IUnknown {
#endif
    virtual HRESULT STDMETHODCALLTYPE GetGeometry(ID2D1Geometry**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetGeometryUsingFactory(ID2D1Factory*,ID2D1Geometry**) = 0;
};
#if defined(__MINGW32__)
__CRT_UUID_DECL(MosaicGeometryInterop,0x0657af73,0x53fd,0x47cf,0x84,0xff,0xc8,0x49,0x2d,0x2a,0x80,0xa3)
#endif
#endif

namespace taskbar_visual {
// Geometry is immutable after Close. Use a multi-threaded D2D factory since
// the composition consumer may request geometry on a different thread.
inline winrt::com_ptr<ID2D1Factory> geometryFactory() {
    winrt::com_ptr<ID2D1Factory> factory;
    constexpr IID iid={0x06152247,0x6f50,0x465a,{0x92,0x45,0x11,0x8b,0xfd,0x3b,0x60,0x07}};
    winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED,iid,nullptr,factory.put_void()));
    return factory;
}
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
struct GeometrySource : winrt::implements<GeometrySource,winrt::Windows::Graphics::IGeometrySource2D,MosaicGeometryInterop> {
    winrt::com_ptr<ID2D1PathGeometry> path;
    explicit GeometrySource(winrt::com_ptr<ID2D1PathGeometry> value):path(std::move(value)) {}
    HRESULT STDMETHODCALLTYPE GetGeometry(ID2D1Geometry** result) noexcept override {
        if (!result) return E_POINTER;
        *result=path.get();
        (*result)->AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE TryGetGeometryUsingFactory(ID2D1Factory* factory,ID2D1Geometry** result) noexcept override {
        if (!result) return E_POINTER;
        *result=nullptr;
        if (!factory) return E_INVALIDARG;
        winrt::com_ptr<ID2D1PathGeometry> copy;
        HRESULT hr=factory->CreatePathGeometry(copy.put());
        if (FAILED(hr)) return hr;
        winrt::com_ptr<ID2D1GeometrySink> sink;
        hr=copy->Open(sink.put());
        if (FAILED(hr)) return hr;
        const HRESULT streamed=path->Stream(sink.get());
        hr=sink->Close();
        if (FAILED(streamed)) return streamed;
        if (FAILED(hr)) return hr;
        *result=copy.detach();
        return S_OK;
    }
};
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
            comp::CompositionPath path{winrt::make<GeometrySource>(std::move(geometry))};
            auto nextShape=visual.Compositor().CreateSpriteShape(visual.Compositor().CreatePathGeometry(path));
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

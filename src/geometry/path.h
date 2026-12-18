#pragma once
#include <winrt/Windows.UI.Composition.h>
#include <winrt/base.h>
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
namespace comp=winrt::Windows::UI::Composition;
// Geometry is immutable after Close. Use a multi-threaded D2D factory since
// the composition consumer may request geometry on a different thread.
inline winrt::com_ptr<ID2D1Factory> geometryFactory() {
    winrt::com_ptr<ID2D1Factory> factory;
    constexpr IID iid={0x06152247,0x6f50,0x465a,{0x92,0x45,0x11,0x8b,0xfd,0x3b,0x60,0x07}};
    winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED,iid,nullptr,factory.put_void()));
    return factory;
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
inline comp::CompositionPathGeometry compositionGeometry(comp::Compositor const& compositor,
        winrt::com_ptr<ID2D1PathGeometry> const& geometry) {
    return compositor.CreatePathGeometry(comp::CompositionPath{winrt::make<GeometrySource>(geometry)});
}
}

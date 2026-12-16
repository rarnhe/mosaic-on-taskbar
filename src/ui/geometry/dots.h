#pragma once
#include "path.h"
#include "../mosaic/raster.h"
#include <cmath>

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
}

#pragma once
#include "path.h"
#include "../mosaic/raster.h"
#include <cmath>
#include <map>

namespace taskbar_visual {
template<class Emit>
inline winrt::com_ptr<ID2D1PathGeometry> dotPath(unsigned rows,double scale,bool vertical,Emit emit) {
    if (!rows || rows>32 || !std::isfinite(scale) || scale<=0) throw winrt::hresult_invalid_argument();
    auto factory=geometryFactory();
    winrt::com_ptr<ID2D1PathGeometry> path;
    winrt::check_hresult(factory->CreatePathGeometry(path.put()));
    winrt::com_ptr<ID2D1GeometrySink> sink;
    winrt::check_hresult(path->Open(sink.put()));
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    const float size=static_cast<float>(mosaic::dot/scale);
    emit([&](size_t x,unsigned y) {
        const float along=static_cast<float>(x*mosaic::pitch/scale);
        const float cross=static_cast<float>(y*mosaic::pitch/scale);
        const float l=vertical?cross:along,t=vertical?along:cross;
        sink->BeginFigure({l,t},D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine({l+size,t});
        sink->AddLine({l+size,t+size});
        sink->AddLine({l,t+size});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    });
    winrt::check_hresult(sink->Close());
    return path;
}
inline winrt::com_ptr<ID2D1PathGeometry> dotGeometry(mosaic::Columns const& data,unsigned rows,double scale,bool vertical) {
    return dotPath(rows,scale,vertical,[&](auto add) {
        for (size_t x=0;x<data.size();++x) for (unsigned y=0;y<rows;++y)
            if (data[x]&(mosaic::Column{1}<<y)) add(x,y);
    });
}
struct DotLayer {mosaic::DotColor color;winrt::com_ptr<ID2D1PathGeometry> path;};
inline std::vector<DotLayer> dotLayers(mosaic::Raster const& raster,double scale,bool vertical,
                                       unsigned seed=0,bool light=false) {
    if (!raster.rows || raster.rows>32) throw winrt::hresult_invalid_argument();
    auto foreground=raster.data;
    std::map<mosaic::DotColor,std::vector<mosaic::ColoredDot>> groups;
    auto colors=raster.colors;
    for (unsigned i=0;i<raster.accents.size();++i)
        colors.push_back(mosaic::accent(raster.accents[i],seed,i,light));
    for (auto const& dot:colors) {
        if (!dot.color || dot.along>=foreground.size() || dot.cross>=raster.rows ||
            !(foreground[dot.along]&(mosaic::Column{1}<<dot.cross))) continue;
        foreground[dot.along]&=~(mosaic::Column{1}<<dot.cross);
        groups[dot.color].push_back(dot);
    }
    // Foreground is always the first layer, even for a fully colored glyph.
    std::vector<DotLayer> result;
    result.push_back({0,dotGeometry(foreground,raster.rows,scale,vertical)});
    for (auto const& [color,positions]:groups)
        result.push_back({color,dotPath(raster.rows,scale,vertical,[&](auto add) {
            for (auto const& dot:positions) add(dot.along,dot.cross);
        })});
    return result;
}
}

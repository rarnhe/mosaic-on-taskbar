#pragma once
#include "directwrite.h"
#include <memory>
#include "../shared/strip.h"
#include <winrt/Windows.UI.Xaml.Shapes.h>

namespace mosaic {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;

inline Media::GeometryGroup geometry(Columns const& data,unsigned lines,double scale,bool vertical) {
    Media::GeometryGroup group;
    const auto children=group.Children();
    const float size=static_cast<float>(dot/scale);
    for (size_t x=0;x<data.size();++x) {
        for (unsigned y=0;y<lines;++y) {
            if (!(data[x]&(Column{1}<<y))) continue;
            Media::RectangleGeometry rect;
            const float along=static_cast<float>(x*pitch/scale),across=static_cast<float>(y*pitch/scale);
            rect.Rect({vertical?across:along,vertical?along:across,size,size});
            children.Append(rect);
        }
    }
    return group;
}

// Reuse DirectWrite sampling across the slices on a dispatcher. Keep no
// strong reference after the last renderer using this text has gone away.
struct Raster {
    std::wstring text;
    unsigned rows;
    bool vertical,square;
    Columns data;
};
inline std::shared_ptr<const Raster> rasterFor(std::wstring const& text,unsigned rows,bool up,bool square) {
    static thread_local std::weak_ptr<const Raster> last;
    auto r=last.lock();
    if (!r || r->text!=text || r->rows!=rows || r->vertical!=up || r->square!=square) {
        r=std::make_shared<Raster>(Raster{text,rows,up,square,encodeAlpha(text,rows,up,square)});
        last=r;
    }
    return r;
}

class Renderer {
    motion::Strip strip;
    Shapes::Path first,second;
    std::shared_ptr<const Raster> raster;
    double cachedScale=0;
    std::wstring value;
    unsigned cachedRows=0;
    bool cachedVertical=false,cachedSquare=false;
public:
    explicit Renderer(native_peer::PeerSet& peers) {
        strip.attach(peers,first,second);
        Media::SolidColorBrush white(winrt::Windows::UI::Color{255,255,255,255});
        for (auto const& path:{first,second}) {
            path.Stretch(Media::Stretch::None);
            path.Fill(white);
        }
    }
    void hide() { strip.hide(); }
    bool animated() const { return strip.animated(); }
    void configure(std::wstring_view text) {
        strip.hide();
        value=text;
        cachedScale=0;
    }
    bool draw(watcher::Region const& region,double dt) {
        const bool up=region.vertical;
        const double scale=region.scale;
        auto band=region;
        auto box=layout::flow(region.area,up);
        if (region.sharedOverlay && !region.taskbarHost) {
            box.y=0;
            box.height=up?region.host.ActualWidth():region.host.ActualHeight();
            auto clipped=watcher::finishRegion(region.host,layout::flow(box,up));
            if (!clipped) return false;
            band.area=clipped->area;
            box=layout::flow(band.area,up);
        }
        const auto pixels=std::floor(box.height*scale+1e-6);
        const unsigned lines=region.dotRows?region.dotRows:gridRows(pixels);
        if (!lines || box.width*scale<dot) return false;
        const double thickness=extent(lines)/scale;
        const double cross=box.y+std::floor((pixels-extent(lines))/2)/scale;
        const bool square=region.referenceRows!=0;
        const bool rebuild=square!=cachedSquare || cachedRows!=lines || cachedScale!=scale || cachedVertical!=up;
        if (rebuild) raster=rasterFor(value,lines,up,square);
        auto const& data=raster->data;
        if (data.empty()) return false;
        const double period=data.size()*pitch/scale;
        if (rebuild) {
            for (auto const& path:{first,second}) {
                path.Width(up?thickness:period);
                path.Height(up?period:thickness);
                path.Data(geometry(data,lines,scale,up));
            }
            cachedRows=lines;
            cachedScale=scale;
            cachedVertical=up;cachedSquare=square;
        }
        // Exclude the trailing blank column when deciding whether the text fits.
        const double visibleLength=extent(static_cast<unsigned>(data.size()-1))/scale;
        auto loop=motion::Loop::dots(period,static_cast<int32_t>(data.size()));
        if (square) loop.seconds=double(data.size()/(lines+1))*(region.referenceRows+1)*0.1;
        return strip.draw(band,cross,box.width,thickness,square?period:visibleLength,loop,dt);
    }
};
}

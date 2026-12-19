#pragma once
#include "normal.h"
#include "mosaic.h"
#include "../taskbar/region.h"

namespace taskbar_visual {
// Plain scene description and immutable geometry can cross apartments.
// Only Screen creates visuals and brushes, on its own dispatcher.
struct Scene {
    taskbar_ipc::Display content;
    unsigned rows,seed;
    double scale;
    bool vertical,light;
    bool operator==(Scene const&) const = default;
};
struct PreparedScene {
    std::shared_ptr<const NormalRaster> title,message;
    std::shared_ptr<const mosaic::Raster> dots;
    std::vector<DotLayer> layers;
};
inline PreparedScene prepare(Scene const& s) {
    PreparedScene p;
    auto const& d=s.content;
    if (d.mode==taskbar_ipc::Mode::normal) {
        if (!d.title.empty()) p.title=normalRaster(d.title,true,s.vertical,false);
        if (!d.message.empty()) p.message=normalRaster(d.message,false,s.vertical,false);
    } else if (d.mode==taskbar_ipc::Mode::mosaic && s.rows && !d.title.empty()) {
        p.dots=mosaic::rasterFor(d.title,s.rows,s.vertical,false);
        p.layers=dotLayers(*p.dots,s.scale,s.vertical,s.seed,s.light);
    }
    return p;
}
}

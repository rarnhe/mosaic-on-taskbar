#pragma once
#include "directwrite.h"
#include <memory>

namespace mosaic {
// Reuse DirectWrite sampling across the slices on a dispatcher. Keep no
// strong reference after the last renderer using this text has gone away.
struct Raster {
    std::wstring text;
    unsigned rows;
    bool vertical,square;
    Columns data;
    std::vector<ColoredDot> colors;
    std::vector<Candidates> accents;
};
inline std::shared_ptr<const Raster> rasterFor(std::wstring const& text,unsigned rows,bool up,bool square) {
    static thread_local std::weak_ptr<const Raster> last;
    auto r=last.lock();
    if (!r || r->text!=text || r->rows!=rows || r->vertical!=up || r->square!=square) {
        std::vector<Candidates> accents;
        auto sampled=encodeColored(text,rows,up,square,&accents);
        r=std::make_shared<Raster>(Raster{text,rows,up,square,std::move(sampled.data),std::move(sampled.colors),std::move(accents)});
        last=r;
    }
    return r;
}

}

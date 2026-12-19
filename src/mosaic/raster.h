#pragma once
#include "directwrite.h"
#include "../geometry/cache.h"

namespace mosaic {
struct Raster {
    std::wstring text;
    unsigned rows;
    bool vertical,square;
    Columns data;
    std::vector<ColoredDot> colors;
    std::vector<Candidates> accents;
};
inline std::shared_ptr<const Raster> rasterFor(std::wstring const& text,unsigned rows,bool up,bool square) {
    auto& cache=glyphs::Cache<Raster>::current();
    auto r=cache.find([&](auto const& v) {
        return v.text==text && v.rows==rows && v.vertical==up && v.square==square;
    });
    if (!r) {
        std::vector<Candidates> accents;
        auto sampled=encodeColored(text,rows,up,square,&accents);
        r=std::make_shared<Raster>(Raster{text,rows,up,square,std::move(sampled.data),std::move(sampled.colors),std::move(accents)});
        cache.remember(r);
    }
    return r;
}

}

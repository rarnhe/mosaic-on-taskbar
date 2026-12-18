#pragma once
#include "sampling.h"
#include <map>
namespace mosaic {
// Zero means the existing foreground brush. Fixed palette colors are opaque
// ARGB (including black, which must not be confused with foreground).
using DotColor=uint32_t;
inline constexpr DotColor fixedColor(uint8_t r,uint8_t g,uint8_t b) {
    return 0xff000000u|(uint32_t(r)<<16)|(uint32_t(g)<<8)|uint32_t(b);
}
struct ColoredDot {size_t along;unsigned cross;DotColor color;};
struct ColoredColumns {
    Columns data;
    std::vector<ColoredDot> colors;
};
struct Glyph {
    Columns data;
    // Only allocated for a glyph that has supported color layers.
    std::vector<DotColor> colors; // x * rows + y
};
// Keep the strongest visible source palette contribution per sample pixel.
// Coverage is accumulated separately; no antialias-generated brush colors.
struct PalettePixel {
    DotColor color=0;
    uint8_t weight=0;
    void over(DotColor next,unsigned coverage) {
        const auto visible=(unsigned(weight)*(255-coverage)+127)/255;
        if (next==color) weight=static_cast<uint8_t>(coverage+visible);
        else if (coverage>=visible) {color=next;weight=static_cast<uint8_t>(coverage);}
        else weight=static_cast<uint8_t>(visible);
    }
};
inline std::vector<DotColor> sampleColors(PalettePixel const* pixels,int stride,int w,int h,
                                         Columns const& dots,unsigned rows) {
    if (!pixels || stride<w || w<=0 || h<=0 || dots.empty() || !rows || rows>32) return {};
    const unsigned nx=static_cast<unsigned>(dots.size());
    std::vector<DotColor> result(size_t(nx)*rows);
    for (unsigned x=0;x<nx;++x) for (unsigned y=0;y<rows;++y) {
        if (!(dots[x]&(Column{1}<<y))) continue;
        const int l=x*w/nx,r=(std::max)(l+1,int((x+1)*w/nx));
        const int t=y*h/rows,b=(std::max)(t+1,int((y+1)*h/rows));
        std::map<DotColor,unsigned> votes;
        for (int j=t;j<b;++j) for (int i=l;i<r;++i) {
            auto p=pixels[j*stride+i];
            if (p.weight) votes[p.color]+=p.weight;
        }
        unsigned best=0;
        for (auto const& [color,weight]:votes)
            if (weight>best) {best=weight;result[size_t(x)*rows+y]=color;}
    }
    return result;
}
inline Glyph squareGlyph(Glyph const& glyph,unsigned rows) {
    if (glyph.data.size()==rows) return glyph;
    Glyph result{Columns(rows),{}};
    if (!glyph.colors.empty()) result.colors.resize(size_t(rows)*rows);
    const size_t n=(std::min)(glyph.data.size(),size_t(rows));
    if (!n) return result;
    const size_t pad=(rows-n)/2;
    for (size_t x=0;x<n;++x) {
        for (size_t i=x*glyph.data.size()/n;i<(x+1)*glyph.data.size()/n;++i) {
            result.data[x+pad]|=glyph.data[i];
            if (!glyph.colors.empty()) for (unsigned y=0;y<rows;++y) {
                auto color=glyph.colors[i*rows+y];
                auto& dest=result.colors[(x+pad)*rows+y];
                if (color && !dest) dest=color;
            }
        }
    }
    return result;
}
inline void appendColored(ColoredColumns& result,Glyph const& glyph,unsigned rows,bool vertical) {
    // Vertical callers already fit the glyph to a square. Match the same
    // spacing and transposition used by the original bit-mask representation.
    const size_t base=result.data.size()+(result.data.empty()?0:1);
    append(result.data,glyph.data,rows,vertical);
    if (!glyph.colors.empty()) for (size_t x=0;x<glyph.data.size();++x)
        for (unsigned y=0;y<rows;++y) {
            auto color=glyph.colors[x*rows+y];
            if (color && (glyph.data[x]&(Column{1}<<y)))
                result.colors.push_back({base+(vertical?y:x),static_cast<unsigned>(vertical?x:y),color});
        }
}
}

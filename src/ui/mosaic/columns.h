#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>
#include <utility>
namespace mosaic {
using Column=uint32_t;
using Columns=std::vector<Column>;
inline constexpr unsigned dot=2, pitch=dot+1, margin=2*dot;
inline constexpr unsigned extent(unsigned n) { return n?(n-1)*pitch+dot:0; }

// Each vertical entry describes a screen row. Keep each glyph upright and
// center narrow Latin glyphs instead of rotating the entire message.
inline void append(Columns& out,Columns const& glyph,unsigned lines,bool vertical) {
    if (!out.empty()) out.push_back(0); // 2 pitches minus one dot = 4 clear pixels
    if (!vertical) { out.insert(out.end(),glyph.begin(),glyph.end()); return; }
    const auto n=(std::min)(static_cast<unsigned>(glyph.size()),lines);
    const auto pad=(lines-n)/2;
    for (unsigned y=0;y<lines;++y) {
        Column row=0;
        for (unsigned x=0;x<n;++x) {
            const auto l=x*glyph.size()/n,r=(x+1)*glyph.size()/n;
            for (auto i=l;i<r;++i) if (glyph[i]&(Column{1}<<y)) row|=Column{1}<<(x+pad);
        }
        out.push_back(row);
    }
}
}

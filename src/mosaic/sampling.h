#pragma once
#include "columns.h"

namespace mosaic {
inline unsigned gridRows(double pixels) {
    if (!std::isfinite(pixels) || pixels<2*margin+extent(5)) return 0;
    return static_cast<unsigned>((std::min)(32.0,std::floor((pixels-2*margin+pitch-dot)/pitch)));
}
inline bool han(uint32_t c) {
    return (c>=0x3400 && c<=0x4dbf) || (c>=0x4e00 && c<=0x9fff) ||
        (c>=0xf900 && c<=0xfaff) || (c>=0x20000 && c<=0x323af);
}

// Average coverage normally. For Han, a thin continuous stroke can fill
// a scanline while contributing very little to the area average. Keep the
// ridge only in the stronger of two adjacent cells, preserving white channels.
inline Columns sample(uint8_t const* alpha,int w,int h,unsigned nx,unsigned ny,bool ideograph) {
    if (!alpha || w<=0 || h<=0 || !nx || !ny || ny>32) return {};
    struct Cell { unsigned mean=0,horizontal=0,vertical=0; };
    std::vector<Cell> cells((nx+2)*(ny+2));
    auto cell=[&](unsigned x,unsigned y)->Cell& { return cells[y*(nx+2)+x]; };
    for (unsigned y=1;y<=ny;++y) for (unsigned x=1;x<=nx;++x) {
        int l=(x-1)*w/nx,t=(y-1)*h/ny;
        int r=(std::max)(l+1,int(x*w/nx)),b=(std::max)(t+1,int(y*h/ny));
        auto& c=cell(x,y);
        unsigned sum=0;
        for (int j=t;j<b;++j) {
            unsigned line=0;
            for (int i=l;i<r;++i) line+=alpha[j*w+i];
            sum+=line;
            if (ideograph) c.horizontal=(std::max)(c.horizontal,line/(r-l));
        }
        c.mean=sum/((b-t)*(r-l));
        if (ideograph) for (int i=l;i<r;++i) {
            unsigned line=0;
            for (int j=t;j<b;++j) line+=alpha[j*w+i];
            c.vertical=(std::max)(c.vertical,line/(b-t));
        }
    }
    Columns result(nx);
    for (unsigned y=1;y<=ny;++y) for (unsigned x=1;x<=nx;++x) {
        auto c=cell(x,y);
        bool lit=c.mean>=80;
        if (ideograph) {
            const auto up=cell(x,y-1).mean,down=cell(x,y+1).mean;
            const auto left=cell(x-1,y).mean,right=cell(x+1,y).mean;
            const bool ridge=(c.horizontal>=150 && c.mean>up && c.mean>=down) ||
                             (c.vertical>=150 && c.mean>left && c.mean>=right);
            const bool valley=(c.mean+26<(std::min)(up,down) ||
                               c.mean+26<(std::min)(left,right));
            lit=(c.mean>=96 || (c.mean>=18 && ridge)) && !(valley && c.mean<165 && !ridge);
        }
        if (lit) result[x-1]|=Column{1}<<(y-1);
    }
    return result;
}
}

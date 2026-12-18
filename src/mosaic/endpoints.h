#pragma once
#include "color.h"

namespace mosaic {
inline uint32_t mix(uint32_t v) {
    v^=v>>16;v*=0x7feb352du;
    v^=v>>15;v*=0x846ca68bu;
    return v^(v>>16);
}
struct Point {unsigned x,y;};
using Candidates=std::vector<Point>;
// Zhang-Suen thinning on a scratch mask only. An endpoint is a visual
// approximation, not a reconstruction of the font's pen order.
inline Candidates endpoints(Columns mask,unsigned rows) {
    if (!rows || rows>32) return {};
    auto lit=[&](int x,int y) {
        return unsigned(x)<mask.size() && unsigned(y)<rows && (mask[x]&(Column{1}<<y));
    };
    bool changed;
    do {
        changed=false;
        for (int phase=0;phase<2;++phase) {
            auto next=mask;
            for (int x=0;x<int(mask.size());++x) for (int y=0;y<int(rows);++y) {
                if (!lit(x,y)) continue;
                const bool p[]={lit(x,y-1),lit(x+1,y-1),lit(x+1,y),lit(x+1,y+1),
                                lit(x,y+1),lit(x-1,y+1),lit(x-1,y),lit(x-1,y-1)};
                int n=0,runs=0;
                for (int i=0;i<8;++i) {n+=p[i];runs+=!p[i] && p[(i+1)%8];}
                if (n<2 || n>6 || runs!=1) continue;
                if (phase ? (p[0] && p[6] && (p[2] || p[4]))
                          : (p[2] && p[4] && (p[0] || p[6]))) continue;
                next[x]&=~(Column{1}<<y);
            }
            // Avoid erasing tiny solid punctuation in a single pass.
            if (next!=mask && std::any_of(next.begin(),next.end(),[](Column v){return v!=0;})) {
                mask.swap(next);changed=true;
            }
        }
    } while (changed);
    Candidates ends,corners,other;
    for (int x=0;x<int(mask.size());++x) for (int y=0;y<int(rows);++y) if (lit(x,y)) {
        int n=0,dx=0,dy=0;
        for (int i=-1;i<=1;++i) for (int j=-1;j<=1;++j)
            if ((i || j) && lit(x+i,y+j)) {++n;dx+=i;dy+=j;}
        auto& list=n==1?ends:(dx || dy)?corners:other;
        list.push_back({unsigned(x),unsigned(y)});
    }
    return !ends.empty()?ends:!corners.empty()?corners:other;
}
inline ColoredDot accent(Candidates const& points,unsigned seed,unsigned index,bool light) {
    constexpr DotColor palette[2][8]={
        {0xffff6b6b,0xffffad42,0xffffe066,0xff69db7c,0xff38d9d9,0xff74c0fc,0xffb197fc,0xfff783ac},
        {0xffd32f2f,0xffc45a00,0xff946000,0xff218739,0xff007d82,0xff1565c0,0xff7048c8,0xffc22568}};
    const auto random=mix(seed+0x9e3779b9u*(index+1));
    auto point=points[random%points.size()];
    return {point.x,point.y,palette[light][random>>29]};
}
}

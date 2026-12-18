#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace motion {
// Both the compositor and the timer fallback consume this same loop.
struct Loop {
    double distance=0,seconds=0;
    int32_t steps=0;
    static Loop text(double width) { return {width+16,(width+16)/24,0}; }
    static Loop dots(double width,int32_t count) { return {width,count*0.1,count}; }
    double progress(double elapsed) const {
        return seconds>0?std::fmod((std::max)(0.0,elapsed),seconds)/seconds:0;
    }
    double offset(double elapsed) const {
        const double fraction=progress(elapsed);
        return steps?distance*std::fmod(std::floor(fraction*steps+1e-9),steps)/steps:distance*fraction;
    }
    bool operator==(Loop const&) const = default;
};
}

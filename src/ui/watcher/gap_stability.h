#pragma once
#include "layout_policy.h"
#include <chrono>

namespace layout {
using GapClock=std::chrono::steady_clock;
// Root-space geometry prevents a moving panel origin from disguising a
// moving StartButton. Panel width itself is deliberately not a sample field.
struct GapReading {
    Box weather,start;
    double panelX,panelY,panelHeight,proposedWidth,gap;
    unsigned revision;
    GapSide side=GapSide::rightOfWeather;
    bool valid() const {
        return validSize(weather.width,weather.height) && validSize(start.width,start.height) &&
            positive(panelHeight) && positive(proposedWidth) && positive(gap) &&
            std::isfinite(panelX) && std::isfinite(panelY) &&
            std::isfinite(weather.x) && std::isfinite(weather.y) &&
            std::isfinite(start.x) && std::isfinite(start.y);
    }
    bool matches(GapReading const& b,double tolerance=0.5) const {
        auto close=[&](double a,double c){return std::abs(a-c)<=tolerance;};
        auto box=[&](Box a,Box c){return close(a.x,c.x)&&close(a.y,c.y)&&close(a.width,c.width)&&close(a.height,c.height);};
        return side==b.side && revision==b.revision && box(weather,b.weather) && box(start,b.start) &&
            close(panelX,b.panelX) && close(panelY,b.panelY) && close(panelHeight,b.panelHeight) &&
            close(proposedWidth,b.proposedWidth) && close(gap,b.gap);
    }
};
class GapStability {
    std::optional<GapReading> baseline;
    GapClock::time_point next{};
    unsigned count=0;
public:
    void reset(){baseline.reset();count=0;next={};}
    unsigned samples() const {return count;}
    bool observe(std::optional<GapReading> const& reading,GapClock::time_point now) {
        if (!reading || !reading->valid()) {reset();return false;}
        // Check every frame for excursions, but count only 250ms samples.
        if (!baseline || !baseline->matches(*reading)) {
            baseline=reading;count=1;next=now+std::chrono::milliseconds(250);
        } else if (now>=next && count<4) {
            ++count;next=now+std::chrono::milliseconds(250);
        }
        return count>=4;
    }
};
inline constexpr double startClearance=0.0;
inline double expansionWidth(GapReading const& r) {
    return std::floor(r.proposedWidth-startClearance);
}
}

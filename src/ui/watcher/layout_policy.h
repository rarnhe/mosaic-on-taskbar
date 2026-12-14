#pragma once
// ===== layout_policy =====
#include <cmath>
#include <algorithm>
#include <initializer_list>
#include <string_view>
#include <optional>
namespace layout {
inline bool positive(double value){return std::isfinite(value)&&value>0;}
inline bool validSize(double w,double h){return positive(w)&&positive(h);}
inline bool inside(double x,double y,double w,double h,double outerW,double outerH){
    constexpr double epsilon=0.5;
    return validSize(w,h)&&validSize(outerW,outerH)&&std::isfinite(x)&&std::isfinite(y)&&
        x>=-epsilon&&y>=-epsilon&&x+w<=outerW+epsilon&&y+h<=outerH+epsilon;
}
struct Box { double x, y, width, height; };
// In flow coordinates x always runs along the taskbar. This is its own inverse.
inline Box flow(Box b,bool vertical) {
    return vertical?Box{b.y,b.x,b.height,b.width}:b;
}
enum class GapSide { rightOfWeather, leftOfWeather };
inline bool fits(Box item, Box outer) {
    return inside(item.x-outer.x,item.y-outer.y,item.width,item.height,outer.width,outer.height);
}
inline constexpr double minimumPeerGap=2.0;
inline std::optional<Box> besideWeather(Box button, Box weather, double width, double height) {
    if (!fits(weather,button)) return {};
    const double right=weather.x+weather.width;
    const double spare=button.x+button.width-right-width;
    if (!std::isfinite(spare) || spare<minimumPeerGap) return {};
    const double gap=(std::min)(spare,6.0);
    Box desired{right+gap,button.y+(button.height-height)/2,width,height};
    if (!fits(desired,button)) return {};
    return desired;
}
// Rich modes reserve the preferred gap before measuring/clipping content.
inline std::optional<Box> richPeerRegion(Box button,Box weather) {
    if (!fits(weather,button)) return {};
    const double left=weather.x+weather.width+6.0;
    const double right=button.x+button.width;
    if (!validSize(right-left,button.height)) return {};
    return Box{left,button.y,right-left,button.height};
}
inline constexpr bool weatherGrid(std::wstring_view name){return name==L"AugmentedEntryPointContentGrid";}
}


namespace layout {
// All coordinates are in the same visual root. Never guess a right boundary.
inline std::optional<Box> clearGap(Box weather,Box start,Box band,Box host) {
    if (!validSize(weather.width,weather.height) || !validSize(start.width,start.height) ||
        !validSize(band.width,band.height) || !validSize(host.width,host.height)) return {};
    for (auto b:{weather,start,band,host})
        if (!std::isfinite(b.x) || !std::isfinite(b.y)) return {};
    if (weather.y+weather.height<=start.y || start.y+start.height<=weather.y) return {};
    const double left=(std::max)(weather.x+weather.width,host.x);
    const double right=(std::min)(start.x,host.x+host.width);
    const double top=(std::max)(band.y,host.y);
    const double bottom=(std::min)(band.y+band.height,host.y+host.height);
    if (!validSize(right-left,bottom-top)) return {};
    return Box{left,top,right-left,bottom-top};
}
// Left alignment uses the outer weather button's left edge, not its
// inset content, so the overlay never covers the weather hit area.
inline std::optional<Box> leftTaskGap(Box weatherButton,Box lastIcon,Box host) {
    return clearGap(lastIcon,weatherButton,weatherButton,host);
}
inline std::optional<Box> intersect(Box a,Box b) {
    const double x=(std::max)(a.x,b.x), y=(std::max)(a.y,b.y);
    const double r=(std::min)(a.x+a.width,b.x+b.width), d=(std::min)(a.y+a.height,b.y+b.height);
    if (!validSize(r-x,d-y)) return {};
    return Box{x,y,r-x,d-y};
}
}

namespace layout {
struct PanelPlan { double width,gap; };
inline std::optional<PanelPlan> panelPlan(Box weather,Box start,Box band) {
    if (!validSize(weather.width,weather.height) || !validSize(start.width,start.height) ||
        !validSize(band.width,band.height)) return {};
    for (auto b:{weather,start,band}) if (!std::isfinite(b.x)||!std::isfinite(b.y)) return {};
    if (weather.y+weather.height<=start.y || start.y+start.height<=weather.y) return {};
    const double gap=start.x-weather.x-weather.width;
    // Include any native leading inset, rather than assuming the card starts at x=0.
    const double width=weather.x+weather.width+gap;
    if (!positive(gap)||!positive(width)) return {};
    return PanelPlan{width,gap};
}
}

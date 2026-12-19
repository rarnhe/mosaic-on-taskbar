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
struct Box { double x, y, width, height; bool operator==(Box const&) const = default; };
// In flow coordinates x always runs along the taskbar. This is its own inverse.
inline Box flow(Box b,bool vertical) {
    return vertical?Box{b.y,b.x,b.height,b.width}:b;
}
inline bool fits(Box item,Box outer) {
    return inside(item.x-outer.x,item.y-outer.y,item.width,item.height,outer.width,outer.height);
}
inline std::optional<Box> intersect(Box a,Box b) {
    const double x=(std::max)(a.x,b.x), y=(std::max)(a.y,b.y);
    const double r=(std::min)(a.x+a.width,b.x+b.width), d=(std::min)(a.y+a.height,b.y+b.height);
    if (!validSize(r-x,d-y)) return {};
    return Box{x,y,r-x,d-y};
}
}

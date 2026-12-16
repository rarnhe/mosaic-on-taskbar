#pragma once
#include "host.h"
#include "../shared/motion.h"
#include "../watcher/layout_policy.h"
#include <chrono>

namespace taskbar_visual {
using Clock=std::chrono::steady_clock;
inline winrt::Windows::Foundation::Numerics::float3 alongOffset(double n,bool up) {
    return {up?0.0f:static_cast<float>(n),up?static_cast<float>(n):0.0f,0};
}
// Fixed clip -> logical prefix -> animated offset. Changing a gap's geometry
// never restarts the animation or regenerates a glyph.
class Track {
    comp::ContainerVisual parent{nullptr},viewport{nullptr},prefix{nullptr},moving{nullptr};
    comp::Visual first{nullptr},second{nullptr};
    motion::Loop loop{};
    Clock::time_point epoch{};
    bool vertical=false,active=false,animated=false;
    void stop() {
        if (animated) moving.StopAnimation(L"Offset");
        moving.Offset({0,0,0});animated=false;active=false;loop={};epoch={};
    }
    void start(motion::Loop next,bool up,Clock::time_point origin) {
        stop();loop=next;epoch=origin;vertical=up;active=true;
        try {
            auto compositor=moving.Compositor();
            auto animation=compositor.CreateVector3KeyFrameAnimation();
            comp::CompositionEasingFunction easing{nullptr};
            if (next.steps) {
                auto step=compositor.CreateStepEasingFunction(next.steps);
                step.IsFinalStepSingleFrame(true);easing=step;
            } else easing=compositor.CreateLinearEasingFunction();
            animation.InsertKeyFrame(0,{0,0,0});
            animation.InsertKeyFrame(1,alongOffset(-next.distance,up),easing);
            animation.Duration(winrt::Windows::Foundation::TimeSpan{static_cast<int64_t>(next.seconds*10000000)});
            animation.IterationBehavior(comp::AnimationIterationBehavior::Forever);
            moving.StartAnimation(L"Offset",animation);animated=true;
            auto controller=moving.TryGetAnimationController(L"Offset");
            if (!controller) throw winrt::hresult_error(E_NOINTERFACE);
            controller.Progress(static_cast<float>(next.progress(age())));
        } catch (winrt::hresult_error const&) {
            if (animated) moving.StopAnimation(L"Offset");
            animated=false;
        }
    }
    double age() const {return std::chrono::duration<double>(Clock::now()-epoch).count();}
public:
    explicit Track(comp::ContainerVisual const& root):parent(root) {
        auto c=root.Compositor();
        viewport=c.CreateContainerVisual();prefix=c.CreateContainerVisual();moving=c.CreateContainerVisual();
        viewport.Clip(c.CreateInsetClip());
        viewport.Opacity(0);
        viewport.Children().InsertAtTop(prefix);
        prefix.Children().InsertAtTop(moving);
        root.Children().InsertAtTop(viewport);
    }
    Track(Track const&)=delete;
    Track& operator=(Track const&)=delete;
    ~Track() noexcept {try {stop();parent.Children().Remove(viewport);} catch (...) {}}
    comp::ContainerVisual element() const {return viewport;}
    comp::ContainerVisual logical() const {return prefix;}
    comp::ContainerVisual animationTarget() const {return moving;}
    comp::Visual duplicate() const {return second;}
    bool scrolling() const {return active;}
    bool compositorAnimating() const {return animated;}
    Clock::time_point origin() const {return epoch;}
    void bind(comp::Visual const& a,comp::Visual const& b) {
        moving.Children().RemoveAll();first=a;second=b;
        if (first) moving.Children().InsertAtTop(first);
        if (second) moving.Children().InsertAtTop(second);
    }
    void hide() {viewport.Opacity(0);if (active) stop();}
    bool draw(layout::Box box,bool up,double offset,double total,double contentLength,
              motion::Loop next,Clock::time_point origin) {
        if (!first || !second || !layout::validSize(box.width,box.height) ||
            !layout::positive(contentLength)) {hide();return false;}
        const auto width=static_cast<float>(box.width),height=static_cast<float>(box.height);
        viewport.Offset({static_cast<float>(box.x),static_cast<float>(box.y),0});
        viewport.Size({width,height});
        prefix.Offset(alongOffset(-offset,up));
        const bool scroll=contentLength>total+1e-6 && next.distance>0 && next.seconds>0;
        const float extent=static_cast<float>(scroll?next.distance+contentLength:contentLength);
        prefix.Size({up?width:extent,up?extent:height});
        moving.Size(prefix.Size());
        second.Opacity(scroll?1:0);
        second.Offset(alongOffset(next.distance,up));
        if (scroll) {
            if (!active || loop!=next || vertical!=up || epoch!=origin) start(next,up,origin);
            if (!animated) moving.Offset(alongOffset(-next.offset(age()),up));
        } else if (active) stop();
        viewport.Opacity(1);
        return true;
    }
};
}

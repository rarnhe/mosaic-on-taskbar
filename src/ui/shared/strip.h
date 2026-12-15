#pragma once
#include "motion.h"
#include "peer_set.h"
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>

namespace motion {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
namespace comp=winrt::Windows::UI::Composition;
using Preview=Hosting::ElementCompositionPreview;

// Only the inner track moves. The outer peer owns a fixed, host-relative clip.
class Strip {
    Canvas viewport,track;
    Media::TranslateTransform fallback;
    comp::Visual visual{nullptr};
    Loop current{};
    double elapsed=0;

    using Clock=std::chrono::steady_clock;
    Clock::time_point epoch{};
    double age() const {return std::chrono::duration<double>(Clock::now()-epoch).count();}
    bool vertical=false;
    void start(Loop loop,bool up,Clock::time_point origin) {
        stop();
        current=loop; vertical=up;epoch=origin;
        try {
            Preview::SetIsTranslationEnabled(track,true);
            auto target=Preview::GetElementVisual(track);
            auto compositor=target.Compositor();
            auto animation=compositor.CreateVector3KeyFrameAnimation();
            comp::CompositionEasingFunction easing{nullptr};
            if (loop.steps) {
                auto step=compositor.CreateStepEasingFunction(loop.steps);
                step.IsFinalStepSingleFrame(true);
                easing=step;
            } else easing=compositor.CreateLinearEasingFunction();
            animation.InsertKeyFrame(0.0f,{0,0,0});
            const float end=-static_cast<float>(loop.distance);
            animation.InsertKeyFrame(1.0f,{up?0.0f:end,up?end:0.0f,0},easing);
            animation.Duration(winrt::Windows::Foundation::TimeSpan{static_cast<int64_t>(loop.seconds*10000000)});
            animation.IterationBehavior(comp::AnimationIterationBehavior::Forever);
            target.StartAnimation(L"Translation",animation);
            visual=target;
            if (epoch!=Clock::time_point{}) {
                // Seek newly mounted islands to the common content epoch.
                auto controller=target.TryGetAnimationController(L"Translation");
                if (!controller) throw winrt::hresult_error(E_NOINTERFACE);
                controller.Progress(static_cast<float>(loop.progress(age())));
            }
        } catch (winrt::hresult_error const&) {
            // Fall back to the same epoch on hosts without seekable animation.
            if (visual) {
                stop();
                current=loop;vertical=up;epoch=origin;
            }
        }
    }
public:
    void attach(native_peer::PeerSet& peers,FrameworkElement const& a,FrameworkElement const& b) {
        peers.append(viewport);
        track.RenderTransform(fallback);
        track.IsHitTestVisible(false);
        viewport.Children().Append(track);
        for (auto const& child:{a,b}) {
            child.IsHitTestVisible(false);
            track.Children().Append(child);
        }
    }
    void stop() {
        if (visual) {
            try {
                visual.StopAnimation(L"Translation");
                visual.Properties().InsertVector3(L"Translation",{0,0,0});
            } catch (winrt::hresult_error const&) {} // host already disconnected
            visual=nullptr;
        }
        if (elapsed) {fallback.X(0);fallback.Y(0);}
        current={}; elapsed=0;epoch={};
    }
    void hide() { stop(); native_peer::hide(viewport); }
    bool animated() const { return visual!=nullptr; }
    bool draw(watcher::Region const& region,double cross,double length,double thickness,
              double contentLength,Loop loop,double dt) {
        const bool up=region.vertical;
        const double width=up?thickness:length,height=up?length:thickness;
        if (viewport.Width()!=width) viewport.Width(width);
        if (viewport.Height()!=height) viewport.Height(height);
        const bool moving=contentLength>(region.total>0?region.total:length);
        // Only the inner track is offset. Each viewport clips its own slice.
        const double x=up?0:-region.offset,y=up?-region.offset:0;
        if (Canvas::GetLeft(track)!=x) Canvas::SetLeft(track,x);
        if (Canvas::GetTop(track)!=y) Canvas::SetTop(track,y);
        auto copy=track.Children().GetAt(1);
        if (copy.Opacity()!=(moving?1:0)) copy.Opacity(moving?1:0);
        const double left=up?0:loop.distance,top=up?loop.distance:0;
        if (Canvas::GetLeft(copy)!=left) Canvas::SetLeft(copy,left);
        if (Canvas::GetTop(copy)!=top) Canvas::SetTop(copy,top);
        const double extent=moving?loop.distance+contentLength:contentLength;
        const double tw=up?thickness:extent,th=up?extent:thickness;
        if (track.Width()!=tw) track.Width(tw);
        if (track.Height()!=th) track.Height(th);
        if (!native_peer::placeClipped(viewport,region,up?cross:region.area.x,up?region.area.y:cross,width,height)) {
            stop(); return false;
        }
        if (!moving) { stop(); return true; }
        if (current!=loop || vertical!=up || epoch!=region.epoch) start(loop,up,region.epoch);
        if (!visual) {
            elapsed=epoch!=Clock::time_point{}?age():elapsed+(std::max)(0.0,dt);
            if (up) fallback.Y(-loop.offset(elapsed)); else fallback.X(-loop.offset(elapsed));
        }
        return true;
    }
};
}

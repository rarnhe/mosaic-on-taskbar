#pragma once
#include "peer_set.h"
#include "../normal/renderer.h"
#include "../mosaic/renderer.h"
#include <memory>

namespace display {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
class Screen {
    native_peer::PeerSet peers;
    const wchar_t* reason=L"not drawn";
    std::unique_ptr<normal::Renderer> normalView;
    std::unique_ptr<mosaic::Renderer> mosaicView;
    std::optional<weather_ipc::Mode> mode;
    std::optional<weather_ipc::Display> content;
    std::chrono::steady_clock::time_point styleAt{};
    bool vertical=false,mixedAxes=false;
    bool ensure(Panel const& host,Grid const& weather,weather_ipc::Mode next,bool privateLayer) {
        if (mode==next && peers.intact(host)) return true;
        remove();
        if (!peers.begin(host,weather,privateLayer)) return false;
        if (next==weather_ipc::Mode::normal) normalView=std::make_unique<normal::Renderer>(peers,mixedAxes);
        else mosaicView=std::make_unique<mosaic::Renderer>(peers);
        mode=next;
        return true;
    }
public:
    const wchar_t* status() const { return reason; }
    bool animated() const {
        return (normalView && normalView->animated()) || (mosaicView && mosaicView->animated());
    }
    void hide() {
        if (normalView) normalView->hide();
        if (mosaicView) mosaicView->hide();
        peers.hideAll();
    }
    void remove() {
        hide();
        peers.remove();
        normalView.reset(); mosaicView.reset(); content.reset(); mode.reset(); styleAt={};
    }
    bool draw(watcher::Region const& region,Grid const& weather,weather_ipc::Display const& value,double dt) {
        if (value.empty()) { remove(); reason=L"no display text"; return false; }
        uint32_t weatherIndex{};
        if (!region.host || (!region.sharedOverlay && !region.host.Children().IndexOf(weather,weatherIndex)) ||
            (region.sharedOverlay && (!region.host.try_as<Canvas>() || region.host.IsHitTestVisible()))) {
            reason=L"weather is not a sibling"; hide(); return false;
        }
        if (mixedAxes!=region.mixedAxes) {
            remove();
            mixedAxes=region.mixedAxes;
        }
        if (!ensure(region.host,weather,value.mode,region.taskbarHost)) { reason=L"foreign display marker"; return false; }
        const bool changed=!content || *content!=value || vertical!=region.vertical;
        vertical=region.vertical;
        bool shown=false;
        if (normalView) {
            auto now=std::chrono::steady_clock::now();
            if (changed || now>=styleAt) {
                normalView->configure(weather,value.title,value.message,region.vertical,region.taskbarHost);
                styleAt=now+std::chrono::seconds(1);
            }
            shown=normalView->draw(region,changed?0:dt);
            reason=shown?L"normal native TextBlock peers placed":L"normal native peers awaiting layout or space";
        } else if (mosaicView) {
            if (changed) mosaicView->configure(value.title);
            shown=mosaicView->draw(region,changed?0:dt);
            reason=shown?L"mosaic vector Path peer placed":L"mosaic vector Path awaiting layout or space";
        }
        content=value;
        if (!shown) hide();
        return shown;
    }
    FrameworkElement element() const { return peers.elements().empty()?nullptr:peers.elements().front(); }
    auto const& elements() const { return peers.elements(); }
};
}

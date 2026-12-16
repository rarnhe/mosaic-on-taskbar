#pragma once
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Composition.h>
#include <cmath>

namespace taskbar_visual {
namespace comp=winrt::Windows::UI::Composition;
using Grid=winrt::Windows::UI::Xaml::Controls::Grid;
using Preview=winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview;

// One hand-in visual per native host. Keep all references on the host's
// dispatcher. Never replace a foreign child visual or mutate XAML Children.
class Host {
    winrt::weak_ref<Grid> owner;
    comp::ContainerVisual root{nullptr};
public:
    Host()=default;
    Host(Host const&)=delete;
    Host& operator=(Host const&)=delete;
    ~Host() noexcept { try { detach(); } catch (...) {} }

    comp::ContainerVisual element() const { return root; }
    bool intact(Grid const& host) const {
        return root && host && owner.get()==host &&
            Preview::GetElementChildVisual(host)==root;
    }
    void hide() {
        if (root) root.Opacity(0);
    }
    void detach() {
        if (root) {
            hide();
            if (auto host=owner.get(); host && Preview::GetElementChildVisual(host)==root)
                Preview::SetElementChildVisual(host,nullptr);
            root.Children().RemoveAll();
        }
        root=nullptr;
        owner={};
    }
    bool ensure(Grid const& host) {
        if (!host) { detach(); return false; }
        const auto w=static_cast<float>(host.ActualWidth());
        const auto h=static_cast<float>(host.ActualHeight());
        if (!std::isfinite(w) || !std::isfinite(h) || w<=0 || h<=0) {
            hide();
            return false;
        }
        if (!intact(host)) {
            detach();
            if (Preview::GetElementChildVisual(host)) return false;
            auto compositor=Preview::GetElementVisual(host).Compositor();
            auto next=compositor.CreateContainerVisual();
            next.Opacity(0);
            next.Size({w,h});
            next.Clip(compositor.CreateInsetClip());
            owner=winrt::make_weak(host);
            root=next;
            Preview::SetElementChildVisual(host,root);
        }
        if (root.Size().x!=w || root.Size().y!=h) root.Size({w,h});
        return true;
    }
};
}

#pragma once
#include "../shared/strip.h"
#include <dwrite.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <vector>

namespace normal {
// Used only when horizontal and vertical bars coexist. A proportional line
// and a stack of upright characters otherwise have different loop periods.
// Shape the complete string before making cells, never split at a viewport.
inline std::vector<DWRITE_CLUSTER_METRICS> clusters(std::wstring_view value) {
    winrt::com_ptr<IDWriteFactory> factory;
    constexpr IID iid={0xb859ee5a,0xd838,0x4b5b,{0xa2,0xe8,0x1a,0xdc,0x7d,0x93,0xdb,0x48}};
    winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,iid,
        reinterpret_cast<IUnknown**>(factory.put())));
    winrt::com_ptr<IDWriteTextFormat> format;
    winrt::check_hresult(factory->CreateTextFormat(L"Microsoft YaHei UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,12,L"zh-CN",format.put()));
    winrt::com_ptr<IDWriteTextLayout> line;
    winrt::check_hresult(factory->CreateTextLayout(value.data(),static_cast<UINT32>(value.size()),
                                                  format.get(),65536,64,line.put()));
    std::vector<DWRITE_CLUSTER_METRICS> result(value.size());
    UINT32 count{};
    winrt::check_hresult(line->GetClusterMetrics(result.data(),static_cast<UINT32>(result.size()),&count));
    result.resize(count);
    return result;
}
class Cells {
    using CellPanel=winrt::Windows::UI::Xaml::Controls::StackPanel;
    std::wstring text;
    bool vertical=false,lightTheme=false;
public:
    CellPanel first{nullptr},second{nullptr};
    void attach(motion::Strip& strip,native_peer::PeerSet& peers) {
        first=CellPanel{};second=CellPanel{};
        strip.attach(peers,first,second);
    }
    void configure(std::wstring_view next,bool title,bool light,bool up,double& width,double& height) {
        using namespace winrt::Windows::UI::Xaml;
        using namespace winrt::Windows::UI::Xaml::Controls;
        if (text==next && vertical==up && lightTheme==light) return;
        constexpr double pitch=18;
        auto runs=clusters(next);
        const uint8_t v=light?0:255;
        Media::SolidColorBrush brush(winrt::Windows::UI::Color{static_cast<uint8_t>(title?255:179),v,v,v});
        for (auto const& row:{first,second}) {
            row.Children().Clear();
            row.Orientation(up?Orientation::Vertical:Orientation::Horizontal);
            size_t pos=0;
            for (auto const& run:runs) {
                TextBlock block;
                block.Text(winrt::hstring(next.substr(pos,run.length)));
                block.FontSize(title?12:11);
                block.Foreground(brush);
                block.TextAlignment(TextAlignment::Center);
                block.Width(pitch);block.Height(pitch);
                block.IsHitTestVisible(false);
                row.Children().Append(block);
                pos+=run.length;
            }
        }
        width=up?pitch:pitch*runs.size();
        height=up?pitch*runs.size():pitch;
        text=next;vertical=up;lightTheme=light;
    }
};
}

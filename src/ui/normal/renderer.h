#pragma once
#include "../shared/strip.h"
#include "cells.h"
#include <winrt/Windows.UI.Xaml.Media.h>
#include <limits>
#include <vector>

namespace normal {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
struct Sample { TextBlock text{nullptr}; double y=0; };
inline void collect(DependencyObject const& n,Grid const& weather,std::vector<Sample>& samples,unsigned& budget) {
    if (!budget || !n) return;
    --budget;
    if (auto text=n.try_as<TextBlock>();text && watcher::visible(text) &&
        text.ActualHeight()>0 && !text.Text().empty())
        samples.push_back({text,watcher::bounds(text,weather).y});
    watcher::children(n,[&](auto const& child) { if (budget) collect(child,weather,samples,budget); });
}
class Row {
    TextBlock first, second;
    motion::Strip strip;
    Cells cells;
    double width=0,height=0;
    bool configured=false,empty=true,vertical=false;
public:
    void attach(native_peer::PeerSet& peers,bool mixed) {
        if (mixed) {cells.attach(strip,peers);return;}
        first.TextWrapping(TextWrapping::NoWrap);
        second.TextWrapping(TextWrapping::NoWrap);
        strip.attach(peers,first,second);
    }
    void hide() { strip.hide(); }
    bool animated() const { return strip.animated(); }
    void configure(std::wstring_view value,TextBlock const& sample,bool title,bool light,bool up) {
        if (cells.first) {
            empty=value.empty();vertical=up;
            if (!empty) cells.configure(value,title,light,up,width,height);
            return;
        }
        std::wstring stacked;
        if (up) {
            for (auto c:value) {
                if (!stacked.empty() && !(c>=0xdc00 && c<=0xdfff)) stacked+=L'\n';
                stacked+=c;
            }
            value=stacked;
        }
        const auto measured=value.empty()?std::wstring_view(L" "):value;
        bool changed=!configured || empty!=value.empty() || up!=vertical;
        vertical=up;
        for (auto const& t:{first,second}) {
            if (changed) t.TextAlignment(up?TextAlignment::Center:TextAlignment::Left);
            if (std::wstring_view(t.Text())!=measured) { t.Text(winrt::hstring(measured)); changed=true; }
            if (sample) {
                if (t.FontFamily()!=sample.FontFamily()) { t.FontFamily(sample.FontFamily()); changed=true; }
                if (t.FontSize()!=sample.FontSize()) { t.FontSize(sample.FontSize()); changed=true; }
                if (t.FontWeight().Weight!=sample.FontWeight().Weight) { t.FontWeight(sample.FontWeight()); changed=true; }
                if (t.FontStyle()!=sample.FontStyle()) { t.FontStyle(sample.FontStyle()); changed=true; }
                if (t.FontStretch()!=sample.FontStretch()) { t.FontStretch(sample.FontStretch()); changed=true; }
                if (t.Foreground()!=sample.Foreground()) t.Foreground(sample.Foreground());
            } else {
                const double size=title?12:11;
                if (t.FontSize()!=size) { t.FontSize(size); changed=true; }
                const uint8_t v=light?0:255;
                winrt::Windows::UI::Color c{static_cast<uint8_t>(title?255:179),v,v,v};
                auto brush=t.Foreground().try_as<Media::SolidColorBrush>();
                if (!brush || brush.Color()!=c) t.Foreground(Media::SolidColorBrush(c));
            }
        }
        if (!changed) return;
        empty=value.empty();
        // Natural measure first; give only our peers their own measured size.
        // This prevents the narrow native panel from truncating a marquee copy.
        first.ClearValue(FrameworkElement::WidthProperty());
        first.ClearValue(FrameworkElement::HeightProperty());
        const float inf=std::numeric_limits<float>::infinity();
        first.Measure({inf,inf});
        const auto size=first.DesiredSize();
        width=std::ceil(size.Width); height=std::ceil(size.Height);
        for (auto const& t:{first,second}) {
            if (layout::validSize(width,height)) { t.Width(width); t.Height(height); }
        }
        strip.hide(); configured=true;
    }
    // Empty rows consume no vertical space; the remaining row keeps its own style.
    double lineHeight() const { return empty?0:(vertical?width:height); }
    bool draw(watcher::Region const& region,double y,double dt) {
        if (empty) { hide(); return true; }
        if (!layout::validSize(width,height)) return false;
        const double length=vertical?height:width;
        return strip.draw(region,y,layout::flow(region.area,vertical).width,lineHeight(),length,motion::Loop::text(length),dt);
    }
};
class Renderer {
    Row title,message;
public:
    explicit Renderer(native_peer::PeerSet& peers,bool mixed) { title.attach(peers,mixed); message.attach(peers,mixed); }
    void hide() { title.hide(); message.hide(); }
    bool animated() const { return title.animated() || message.animated(); }
    void configure(Grid const& weather,std::wstring_view t,std::wstring_view m,bool up,bool systemStyle=false) {
        std::vector<Sample> samples;
        unsigned budget=256;
        if (!systemStyle) collect(weather,weather,samples,budget);
        std::stable_sort(samples.begin(),samples.end(),[](auto const& a,auto const& b){return a.y<b.y;});
        TextBlock a{nullptr},b{nullptr};
        if (!samples.empty()) {
            a=samples.front().text;
            for (auto const& s:samples) if (s.y>samples.front().y+2) { b=s.text; break; }
        }
        const bool light=weather.ActualTheme()==ElementTheme::Light;
        title.configure(t,a,true,light,up); message.configure(m,b,false,light,up);
    }
    bool draw(watcher::Region const& region,double dt) {
        const double total=title.lineHeight()+message.lineHeight();
        const auto band=layout::flow(region.area,region.vertical);
        if (total>band.height || total<=0 || band.width<=0) return false;
        const double y=band.y+(band.height-total)/2;
        const bool a=title.draw(region,y,dt);
        const bool b=message.draw(region,y+title.lineHeight(),dt);
        return a && b;
    }
};
}

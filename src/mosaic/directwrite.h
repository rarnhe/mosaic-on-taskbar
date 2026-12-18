#pragma once
#include "endpoints.h"
#include <windows.h>
#include <dwrite.h>
#include <dwrite_2.h>
#include <winrt/base.h>
#include <string_view>
#include <unordered_map>

namespace mosaic {
// DirectWrite selects fallback faces through TextLayout. Capture only the
// coverage of a single scalar, never the taskbar surface or its background.
class AlphaRaster final : public IDWriteTextRenderer {
    winrt::com_ptr<IDWriteFactory> factory;
    winrt::com_ptr<IDWriteFactory2> colorFactory;
    winrt::com_ptr<IDWriteTextFormat> format;
    static constexpr int side=192;
    std::vector<uint8_t> alpha;
    std::vector<BYTE> rgb;
    std::vector<PalettePixel> palette;
    bool colored=false;
    ULONG refs=1;
public:
    AlphaRaster():alpha(side*side),rgb(side*side*3),palette(side*side) {
        constexpr IID iid={0xb859ee5a,0xd838,0x4b5b,{0xa2,0xe8,0x1a,0xdc,0x7d,0x93,0xdb,0x48}};
        winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,iid,
            reinterpret_cast<IUnknown**>(factory.put())));
        colorFactory=factory.try_as<IDWriteFactory2>();
        winrt::check_hresult(factory->CreateTextFormat(L"Microsoft YaHei UI",nullptr,
            DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
            96,L"zh-CN",format.put()));
        winrt::check_hresult(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (id!=IID_IUnknown && id!=__uuidof(IDWriteTextRenderer) && id!=__uuidof(IDWritePixelSnapping))
            return E_NOINTERFACE;
        *out=static_cast<IDWriteTextRenderer*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n=--refs;
        if (!n) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*,BOOL* value) override { *value=TRUE;return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*,DWRITE_MATRIX* m) override { *m={1,0,0,1,0,0};return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*,FLOAT* v) override { *v=1;return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*,FLOAT,FLOAT,DWRITE_UNDERLINE const*,IUnknown*) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*,FLOAT,FLOAT,DWRITE_STRIKETHROUGH const*,IUnknown*) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*,FLOAT,FLOAT,IDWriteInlineObject*,BOOL,BOOL,IUnknown*) override {return E_NOTIMPL;}
private:
    HRESULT mask(FLOAT x,FLOAT y,DWRITE_MEASURING_MODE mode,DWRITE_GLYPH_RUN const* run,
                 DotColor color,unsigned opacity,bool composite) {
        if (!run || !run->glyphCount || !opacity) return S_OK;
        winrt::com_ptr<IDWriteGlyphRunAnalysis> analysis;
        auto hr=factory->CreateGlyphRunAnalysis(run,1,nullptr,DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
                                                 mode,x,y,analysis.put());
        if (FAILED(hr)) return hr;
        RECT b{};
        constexpr auto kind=DWRITE_TEXTURE_CLEARTYPE_3x1;
        hr=analysis->GetAlphaTextureBounds(kind,&b);
        if (FAILED(hr)) return hr;
        b.left=(std::max)(0L,b.left); b.top=(std::max)(0L,b.top);
        b.right=(std::min)(LONG(side),b.right); b.bottom=(std::min)(LONG(side),b.bottom);
        if (b.right<=b.left || b.bottom<=b.top) return S_OK;
        hr=analysis->CreateAlphaTexture(kind,&b,rgb.data(),static_cast<UINT32>(rgb.size()));
        if (FAILED(hr)) return hr;
        size_t k=0;
        for (int j=b.top;j<b.bottom;++j) for (int i=b.left;i<b.right;++i,k+=3) {
            const size_t index=j*side+i;
            const unsigned coverage=((rgb[k]+rgb[k+1]+rgb[k+2]+1)/3*opacity+127)/255;
            if (!coverage) continue;
            auto& pixel=alpha[index];
            if (composite) {
                palette[index].over(color,coverage);
                pixel=static_cast<uint8_t>(coverage+(unsigned(pixel)*(255-coverage)+127)/255);
            } else if (coverage>=pixel) {
                pixel=static_cast<uint8_t>(coverage);
                palette[index]={0,pixel};
            }
        }
        return S_OK;
    }
    static uint8_t channel(float v) {
        return static_cast<uint8_t>(std::lround(std::clamp(v,0.0f,1.0f)*255));
    }
public:
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*,FLOAT x,FLOAT y,DWRITE_MEASURING_MODE mode,
        DWRITE_GLYPH_RUN const* run,DWRITE_GLYPH_RUN_DESCRIPTION const* description,IUnknown*) override {
        if (!run || !run->glyphCount) return S_OK;
        try {
            if (!colorFactory) return mask(x,y,mode,run,0,255,false);
            winrt::com_ptr<IDWriteColorGlyphRunEnumerator> layers;
            auto hr=colorFactory->TranslateColorGlyphRun(x,y,run,description,mode,nullptr,0,layers.put());
            if (hr==DWRITE_E_NOCOLOR) return mask(x,y,mode,run,0,255,false);
            winrt::check_hresult(hr);
            BOOL more=FALSE;
            while (true) {
                winrt::check_hresult(layers->MoveNext(&more));
                if (!more) break;
                DWRITE_COLOR_GLYPH_RUN const* layer=nullptr;
                winrt::check_hresult(layers->GetCurrentRun(&layer));
                const bool fixed=layer->paletteIndex!=0xffff;
                const auto c=layer->runColor;
                const DotColor color=fixed?fixedColor(channel(c.r),channel(c.g),channel(c.b)):0;
                const unsigned opacity=fixed?channel(c.a):255;
                colored|=fixed && opacity!=0;
                winrt::check_hresult(mask(layer->baselineOriginX,layer->baselineOriginY,mode,
                    &layer->glyphRun,color,opacity,true));
            }
            return S_OK;
        } catch (...) {return winrt::to_hresult();}
    }
    Glyph glyph(std::wstring_view value,unsigned lines,bool chinese) {
        winrt::com_ptr<IDWriteTextLayout> layout;
        winrt::check_hresult(factory->CreateTextLayout(value.data(),static_cast<UINT32>(value.size()),
            format.get(),side,side,layout.put()));
        std::fill(alpha.begin(),alpha.end(),0);
        std::fill(palette.begin(),palette.end(),PalettePixel{});
        colored=false;
        winrt::check_hresult(layout->Draw(nullptr,this,8,0));
        DWRITE_TEXT_METRICS metrics{};
        winrt::check_hresult(layout->GetMetrics(&metrics));
        int l=side,t=side,r=0,b=0;
        for (int j=0;j<side;++j) for (int i=0;i<side;++i) if (alpha[j*side+i]>8) {
            l=(std::min)(l,i);t=(std::min)(t,j);r=(std::max)(r,i+1);b=(std::max)(b,j+1);
        }
        if (r<=l) return {Columns((std::max)(1u,unsigned(std::round(lines*metrics.widthIncludingTrailingWhitespace/96)))),{}};
        if (chinese) {
            // Keep the em square even when ink is a single horizontal stroke.
            DWRITE_LINE_METRICS line{};UINT32 count{};
            winrt::check_hresult(layout->GetLineMetrics(&line,1,&count));
            const int origin=std::clamp(int(line.baseline)-82,0,side-96);
            l=(std::min)(l,8); r=(std::max)(r,104);
            t=(std::min)(t,origin); b=(std::max)(b,origin+96);
        } else {
            // Keep punctuation, ascenders and descenders on the same baseline.
            DWRITE_LINE_METRICS line{};UINT32 count{};
            winrt::check_hresult(layout->GetLineMetrics(&line,1,&count));
            t=(std::min)(t,(std::max)(0,int(line.baseline)-76));
            b=(std::max)(b,(std::min)(side,int(line.baseline)+20));
            l=(std::min)(l,8);
            r=(std::min)(side,(std::max)(r,8+int(std::ceil(metrics.widthIncludingTrailingWhitespace))));
        }
        const int w=r-l,h=b-t;
        std::vector<uint8_t> crop(w*h);
        for (int j=0;j<h;++j) std::copy_n(alpha.data()+(t+j)*side+l,w,crop.data()+j*w);
        const auto width=chinese?lines:std::clamp(unsigned(std::round(double(w)*lines/h)),1u,lines*2);
        Glyph result{sample(crop.data(),w,h,width,lines,chinese),{}};
        if (colored) result.colors=sampleColors(palette.data()+t*side+l,side,w,h,result.data,lines);
        return result;
    }
};
// Keep existing scalar layout for ordinary text. Keep common emoji
// sequences (variation selectors, skin tones, ZWJ, keycaps, flag pairs)
// together so DirectWrite can choose their intended color glyphs.
inline uint32_t readScalar(std::wstring_view text,size_t& i) {
    uint32_t c=static_cast<uint16_t>(text[i++]);
    if (c>=0xd800 && c<=0xdbff && i<text.size() && text[i]>=0xdc00 && text[i]<=0xdfff)
        c=0x10000+((c-0xd800)<<10)+(text[i++]-0xdc00);
    return c;
}
inline bool emojiSuffix(uint32_t c) {
    return c==0xfe0e || c==0xfe0f || c==0x20e3 ||
        (c>=0x1f3fb && c<=0x1f3ff) || (c>=0xe0020 && c<=0xe007f);
}
inline bool regionalIndicator(uint32_t c) {return c>=0x1f1e6 && c<=0x1f1ff;}
inline size_t glyphEnd(std::wstring_view text,size_t i,uint32_t first) {
    if (regionalIndicator(first) && i<text.size()) {
        size_t next=i;
        if (regionalIndicator(readScalar(text,next))) i=next;
    }
    while (i<text.size()) {
        size_t next=i;auto c=readScalar(text,next);
        if (emojiSuffix(c)) {i=next;continue;}
        if (c==0x200d && next<text.size()) {readScalar(text,next);i=next;continue;}
        break;
    }
    return i;
}
inline ColoredColumns encodeColored(std::wstring_view text,unsigned lines,bool vertical=false,bool square=false,
                                    std::vector<Candidates>* accents=nullptr) {
    if (text.empty() || !lines || lines>32) return {};
    winrt::com_ptr<AlphaRaster> raster;
    raster.attach(new AlphaRaster);
    std::unordered_map<std::wstring,Glyph> glyphs;
    std::unordered_map<std::wstring,Candidates> cache;
    ColoredColumns result;
    for (size_t i=0;i<text.size();) {
        const size_t start=i;
        const auto c=readScalar(text,i);
        i=glyphEnd(text,i,c);
        std::wstring key(text.substr(start,i-start));
        auto [it,added]=glyphs.try_emplace(std::move(key));
        if (added) {
            auto glyph=raster->glyph(it->first,lines,han(c));
            if (square || vertical) glyph=squareGlyph(glyph,lines);
            it->second=std::move(glyph);
        }
        if (accents && it->second.colors.empty() && (c<0x1f000 || c>=0x20000) && it->first.find(L'\ufe0f')==std::wstring::npos) {
            auto [entry,fresh]=cache.try_emplace(it->first);
            if (fresh) entry->second=endpoints(it->second.data,lines);
            if (!entry->second.empty()) {
                auto& points=accents->emplace_back(entry->second);
                for (auto& pt:points) {
                    if (vertical) std::swap(pt.x,pt.y);
                    pt.x+=static_cast<unsigned>(result.data.size()+(result.data.empty()?0:1));
                }
            }
        }
        appendColored(result,it->second,lines,vertical);
    }
    if (!result.data.empty()) result.data.push_back(0);
    return result;
}
inline Columns encodeAlpha(std::wstring_view text,unsigned lines,bool vertical=false,bool square=false) {
    return encodeColored(text,lines,vertical,square).data;
}
}

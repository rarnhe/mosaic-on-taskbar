#pragma once
#include "../composition/geometry.h"
#include <dwrite.h>
#include <algorithm>
#include <atomic>
#include <string_view>
#include <vector>

namespace outline {
using Path=winrt::com_ptr<ID2D1PathGeometry>;

// Forward DirectWrite's Bezier outlines directly into one winding path.
// DirectWrite sets the fill mode for each glyph run; the final sink must
// receive its fill mode only once, before its first figure.
class Sink final : public ID2D1SimplifiedGeometrySink {
    ID2D1GeometrySink* target;
    float x,y,scale;
    std::atomic<ULONG> refs{1};
    D2D1_POINT_2F point(D2D1_POINT_2F p) const noexcept {
        return {x+p.x*scale,y+p.y*scale};
    }
public:
    Sink(ID2D1GeometrySink* sink,float tx,float ty,float s=1)
        :target(sink),x(tx),y(ty),scale(s) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) noexcept override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (id!=IID_IUnknown && id!=__uuidof(ID2D1SimplifiedGeometrySink)) return E_NOINTERFACE;
        *out=static_cast<ID2D1SimplifiedGeometrySink*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override {return ++refs;}
    ULONG STDMETHODCALLTYPE Release() noexcept override {
        auto n=--refs;if (!n) delete this;return n;
    }
    void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE) noexcept override {}
    void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT flags) noexcept override {
        target->SetSegmentFlags(flags);
    }
    void STDMETHODCALLTYPE BeginFigure(D2D1_POINT_2F start,D2D1_FIGURE_BEGIN begin) noexcept override {
        target->BeginFigure(point(start),begin);
    }
    void STDMETHODCALLTYPE AddLines(D2D1_POINT_2F const* points,UINT32 count) noexcept override {
        for (UINT32 i=0;i<count;++i) target->AddLine(point(points[i]));
    }
    void STDMETHODCALLTYPE AddBeziers(D2D1_BEZIER_SEGMENT const* segments,UINT32 count) noexcept override {
        for (UINT32 i=0;i<count;++i) {
            const auto& b=segments[i];
            const D2D1_BEZIER_SEGMENT next{point(b.point1),point(b.point2),point(b.point3)};
            target->AddBezier(next);
        }
    }
    void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END end) noexcept override {target->EndFigure(end);}
    HRESULT STDMETHODCALLTYPE Close() noexcept override {return S_OK;}
};
class Renderer final : public IDWriteTextRenderer {
    ID2D1GeometrySink* sink;
    std::atomic<ULONG> refs{1};
public:
    explicit Renderer(ID2D1GeometrySink* value):sink(value){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) noexcept override {
        if (!out) return E_POINTER;
        *out=nullptr;
        if (id!=IID_IUnknown && id!=__uuidof(IDWriteTextRenderer) && id!=__uuidof(IDWritePixelSnapping))
            return E_NOINTERFACE;
        *out=static_cast<IDWriteTextRenderer*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override {return ++refs;}
    ULONG STDMETHODCALLTYPE Release() noexcept override {
        auto n=--refs;if (!n) delete this;return n;
    }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*,BOOL* value) noexcept override {*value=TRUE;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*,DWRITE_MATRIX* value) noexcept override {*value={1,0,0,1,0,0};return S_OK;}
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*,FLOAT* value) noexcept override {*value=1;return S_OK;}
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*,FLOAT,FLOAT,DWRITE_UNDERLINE const*,IUnknown*) noexcept override {return S_OK;}
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*,FLOAT,FLOAT,DWRITE_STRIKETHROUGH const*,IUnknown*) noexcept override {return S_OK;}
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*,FLOAT,FLOAT,IDWriteInlineObject*,BOOL,BOOL,IUnknown*) noexcept override {return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*,FLOAT x,FLOAT y,DWRITE_MEASURING_MODE,
        DWRITE_GLYPH_RUN const* run,DWRITE_GLYPH_RUN_DESCRIPTION const*,IUnknown*) noexcept override {
        if (!run || !run->glyphCount) return S_OK;
        try {
            winrt::com_ptr<Sink> shifted;
            shifted.attach(new Sink(sink,x,y));
            return run->fontFace->GetGlyphRunOutline(run->fontEmSize,run->glyphIndices,
                run->glyphAdvances,run->glyphOffsets,run->glyphCount,run->isSideways,
                (run->bidiLevel&1)!=0,shifted.get());
        } catch (...) {return winrt::to_hresult();}
    }
};
class Layout {
    winrt::com_ptr<IDWriteFactory> factory;
    winrt::com_ptr<IDWriteTextFormat> format;
public:
    explicit Layout(bool title) {
        // IDWriteFactory: b859ee5a-d838-4b5b-a2e8-1adc7d93db48.
        constexpr IID actual={0xb859ee5a,0xd838,0x4b5b,{0xa2,0xe8,0x1a,0xdc,0x7d,0x93,0xdb,0x48}};
        winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,actual,
            reinterpret_cast<IUnknown**>(factory.put())));
        winrt::check_hresult(factory->CreateTextFormat(L"Microsoft YaHei UI",nullptr,
            DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
            title?12.0f:11.0f,L"zh-CN",format.put()));
        winrt::check_hresult(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
    }
    winrt::com_ptr<IDWriteTextLayout> shape(std::wstring_view text) const {
        winrt::com_ptr<IDWriteTextLayout> result;
        winrt::check_hresult(factory->CreateTextLayout(text.data(),static_cast<UINT32>(text.size()),
            format.get(),65536,128,result.put()));
        return result;
    }
};
inline Path pathFor(ID2D1Factory* factory,IDWriteTextLayout* layout) {
    Path path;winrt::check_hresult(factory->CreatePathGeometry(path.put()));
    winrt::com_ptr<ID2D1GeometrySink> sink;winrt::check_hresult(path->Open(sink.put()));
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    winrt::com_ptr<Renderer> renderer;renderer.attach(new Renderer(sink.get()));
    const auto hr=layout->Draw(nullptr,renderer.get(),0,0);
    const auto closed=sink->Close();
    winrt::check_hresult(hr);winrt::check_hresult(closed);
    return path;
}
inline D2D1_RECT_F inkBounds(Path const& path) {
    UINT32 figures{};
    winrt::check_hresult(path->GetFigureCount(&figures));
    D2D1_RECT_F b{};
    if (figures) winrt::check_hresult(path->GetBounds(nullptr,&b));
    return b;
}
inline uint32_t scalar(std::wstring_view text,size_t index,size_t* next=nullptr) {
    uint32_t c=static_cast<uint16_t>(text[index++]);
    if (c>=0xd800 && c<=0xdbff && index<text.size()) {
        const uint32_t low=static_cast<uint16_t>(text[index]);
        if (low>=0xdc00 && low<=0xdfff) {c=0x10000+((c-0xd800)<<10)+(low-0xdc00);++index;}
    }
    if (next) *next=index;
    return c;
}
inline uint32_t previous(std::wstring_view text,size_t index) {
    --index;
    if (index && text[index]>=0xdc00 && text[index]<=0xdfff &&
        text[index-1]>=0xd800 && text[index-1]<=0xdbff) --index;
    return scalar(text,index);
}
inline bool regional(uint32_t c) {return c>=0x1f1e6 && c<=0x1f1ff;}
inline bool extender(uint32_t c) {
    if ((c>=0xfe00 && c<=0xfe0f) || (c>=0xe0100 && c<=0xe01ef) ||
        (c>=0x1f3fb && c<=0x1f3ff) || (c>=0xe0020 && c<=0xe007f) || c==0x200c || c==0x20e3) return true;
    if (c>0xffff) return false;
    const wchar_t unit=static_cast<wchar_t>(c);
    WORD kind{};
    return GetStringTypeW(CT_CTYPE3,&unit,1,&kind) &&
        (kind&(C3_NONSPACING|C3_DIACRITIC|C3_VOWELMARK))!=0;
}
struct Span {size_t start,length;};
// DirectWrite shaping boundaries are not Unicode grapheme boundaries.
// Coalesce common combining marks, surrogate pairs, variation selectors,
// joined emoji and regional pairs before building upright/mixed-axis cells.
// Horizontal proportional text always shapes the entire original string.
inline std::vector<Span> cellSpans(std::wstring_view text,IDWriteTextLayout* layout) {
    std::vector<DWRITE_CLUSTER_METRICS> metrics(text.size());
    UINT32 count{};
    if (text.empty()) return {};
    winrt::check_hresult(layout->GetClusterMetrics(metrics.data(),static_cast<UINT32>(metrics.size()),&count));
    std::vector<Span> result;
    size_t pos=0;
    for (UINT32 i=0;i<count;++i) {
        const size_t len=metrics[i].length;
        if (!len || pos+len>text.size()) throw winrt::hresult_error(E_UNEXPECTED);
        bool join=false;
        if (pos && !result.empty()) {
            const auto c=scalar(text,pos),prev=previous(text,pos);
            join=(text[pos]>=0xdc00 && text[pos]<=0xdfff) || extender(c) || c==0x200d || prev==0x200d;
            if (regional(c) && regional(prev)) {
                size_t ri=0;
                for (size_t k=result.back().start;k<pos;) {
                    size_t next;
                    if (regional(scalar(text,k,&next))) ++ri;else ri=0;
                    k=next;
                }
                join|=(ri%2)!=0;
            }
        }
        if (join) result.back().length+=len;else result.push_back({pos,len});
        pos+=len;
    }
    if (pos!=text.size()) throw winrt::hresult_error(E_UNEXPECTED);
    return result;
}
struct Plan {
    Path path;
    float width=0,height=0,x=0,y=0;
    size_t cells=0;
    double length(bool vertical) const {return vertical?height:width;}
    double cross(bool vertical) const {return vertical?width:height;}
};
inline Plan build(std::wstring_view text,bool title,bool up,bool mixed) {
    Plan plan;
    if (text.empty()) return plan;
    Layout layouts(title);
    auto line=layouts.shape(text);
    const auto spans=cellSpans(text,line.get());
    plan.cells=spans.size();
    auto factory=taskbar_visual::geometryFactory();
    if (!up && !mixed) {
        plan.path=pathFor(factory.get(),line.get());
        auto ink=inkBounds(plan.path);
        DWRITE_TEXT_METRICS m{};
        winrt::check_hresult(line->GetMetrics(&m));
        const float left=(std::min)(0.0f,ink.left),top=(std::min)(0.0f,ink.top);
        plan.x=-left;plan.y=-top;
        plan.width=std::ceil((std::max)(m.widthIncludingTrailingWhitespace,ink.right)-left);
        plan.height=std::ceil((std::max)(m.height,ink.bottom)-top);
        return plan;
    }
    constexpr float pitch=18;
    winrt::check_hresult(factory->CreatePathGeometry(plan.path.put()));
    winrt::com_ptr<ID2D1GeometrySink> sink;
    winrt::check_hresult(plan.path->Open(sink.put()));
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    for (size_t i=0;i<spans.size();++i) {
        auto cell=layouts.shape(text.substr(spans[i].start,spans[i].length));
        auto path=pathFor(factory.get(),cell.get());
        auto ink=inkBounds(path);
        const float w=ink.right-ink.left,h=ink.bottom-ink.top;
        if (w<=0 || h<=0) continue; // spaces have an advance, not ink
        const float scale=(std::min)(1.0f,(pitch-1)/(std::max)(w,h));
        const float x=(up?0:pitch*i)+(pitch-w*scale)/2-ink.left*scale;
        const float y=(up?pitch*i:0)+(pitch-h*scale)/2-ink.top*scale;
        winrt::com_ptr<Sink> shifted;shifted.attach(new Sink(sink.get(),x,y,scale));
        winrt::check_hresult(path->Simplify(D2D1_GEOMETRY_SIMPLIFICATION_OPTION_CUBICS_AND_LINES,
            nullptr,0.01f,shifted.get()));
    }
    winrt::check_hresult(sink->Close());
    plan.width=up?pitch:pitch*spans.size();
    plan.height=up?pitch*spans.size():pitch;
    return plan;
}
}

#pragma once
#include "../taskbar/native.h"
#include "../interface/transport.h"
#include "screen.h"
#include <array>
#include <memory>
#include <winrt/Windows.UI.Composition.Desktop.h>
namespace taskbar {
struct RenderLayout {
    std::array<std::unique_ptr<taskbar_visual::Screen>,2> screens;
    std::vector<Section> pending;
    unsigned first=0,visibleMask=0;
    void clear() { screens={}; pending.clear(); first=visibleMask=0; }
    bool draw(winrt::Windows::UI::Composition::ContainerVisual const& root,bool light,
              taskbar_ipc::Frame const& frame) {
        const auto seed=static_cast<unsigned>(frame.epoch.time_since_epoch().count()) ^
                        static_cast<unsigned>(frame.request);
        visibleMask=0;
        for (unsigned i=0;i<screens.size();++i) {
            auto& screen=screens[i];
            const auto& value=frame.at(first+i);
            if (i>=pending.size() || value.empty() || pending[i].length<=0) {
                if (screen) screen->hide();
                continue;
            }
            if (!screen) screen=std::make_unique<taskbar_visual::Screen>(root);
            if (screen->draw(pending[i],value,light,frame.epoch,mosaic::mix(seed+first+i)))
                visibleMask|=1u<<i;
        }
        root.Opacity(visibleMask?1:0);
        return visibleMask!=0;
    }
};

// Same ABI as ICompositorDesktopInterop, including on MinGW without the SDK interop header.
struct DesktopInterop : ::IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateDesktopWindowTarget(HWND,BOOL,void**)=0;
};
inline bool systemOption(const wchar_t* path,const wchar_t* name,bool fallback) {
    DWORD value{},size=sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,path,name,RRF_RT_REG_DWORD,nullptr,&value,&size)==ERROR_SUCCESS?
        value!=0:fallback;
}
inline bool centeredBar() {
    return systemOption(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced",L"TaskbarAl",true);
}
// Project physical controls into the child window's local DIP space. Reserve
// the reflected central group as the task list HWND can under-report icons.
inline std::vector<Section> nativeSections(Bar const& b,double scale,bool centered,
                                          layout::Box start,std::vector<layout::Box> const& controls) {
    const bool up=b.client.height>b.client.width;
    auto local=[&](layout::Box r){return fromScreen(r,b.client.x,b.client.y,scale);};
    auto box=local(b.client);
    auto flow=layout::flow(box,up);
    if (!centerInside(start,b.client)) return {};
    auto head=layout::flow(local(start),up);
    if (centered && head.x<1) return {}; // unarranged secondary Start
    const auto end=centered?(std::max)(head.x+head.width,flow.width-head.x):head.x+head.width;
    std::vector<layout::Box> group{layout::flow({head.x,0,end-head.x,flow.height},up)};
    auto occupied=group;
    for (auto r:controls) if (centerInside(r,b.client)) occupied.push_back(local(r));
    auto space=subtract(box,occupied,up);
    std::vector<Section> result;
    for (auto gap:slotsFor(space,flow,group,up,centered,local(start))) {
        auto left=std::ceil(gap.first*scale),right=std::floor(gap.last*scale);
        result.push_back({left/scale,0,(std::max)(0.,right-left)/scale,flow.height,scale,up});
    }
    return result;
}
inline std::vector<layout::Box> nativeControls(HWND parent) {
    std::vector<layout::Box> boxes;
    EnumChildWindows(parent,[](HWND h,LPARAM data)->BOOL {
        wchar_t cls[96]{};
        RECT r{};
        if (!GetClassNameW(h,cls,96) || !IsWindowVisible(h) || !GetWindowRect(h,&r)) return TRUE;
        std::wstring_view name(cls);
        if (name==L"TrayNotifyWnd" || name==L"MSTaskListWClass" || name==L"ClockButton" ||
            name==L"TrayDummySearchControl" || name==L"TrayShowDesktopButtonWClass") {
            try { reinterpret_cast<std::vector<layout::Box>*>(data)->push_back(pixels(r)); }
            catch (...) { return FALSE; }
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&boxes));
    return boxes;
}
struct DesktopSurface {
    HWND child{};
    winrt::Windows::UI::Composition::Desktop::DesktopWindowTarget target{nullptr};
    winrt::Windows::UI::Composition::ContainerVisual root{nullptr};
    RenderLayout layout;
    Bar bar{};
    std::weak_ptr<int> observation;
    std::vector<Section> exact;
    bool aligned=false,light=false;
    double dpiScale=1;
#ifdef TASKBAR_DIAGNOS
    std::wstring last;
#endif
    std::vector<Section> clipped;
    unsigned clipMask=0;
    void updateClip(double scale) {
        if (clipMask==layout.visibleMask && clipped==layout.pending) return;
        HRGN region=CreateRectRgn(0,0,0,0);
        winrt::check_bool(region!=nullptr);
        for (size_t i=0;i<layout.pending.size();++i) {
            if (!(layout.visibleMask&(1u<<i))) continue;
            auto b=layout.pending[i].box();
            HRGN part=CreateRectRgn(int(std::ceil(b.x*scale)),int(std::ceil(b.y*scale)),
                int(std::floor((b.x+b.width)*scale)),int(std::floor((b.y+b.height)*scale)));
            int result=part?CombineRgn(region,region,part,RGN_OR):ERROR;
            if (part) DeleteObject(part);
            if (result==ERROR) {DeleteObject(region);throw winrt::hresult_error(E_FAIL);}
        }
        // Windows owns the region only after a successful call.
        if (!SetWindowRgn(child,region,TRUE)) {DeleteObject(region);throw winrt::hresult_error(E_FAIL);}
        clipped=layout.pending;
        clipMask=layout.visibleMask;
    }
    bool owns(HWND parent) const {
        return child && IsWindow(child) && GetParent(child)==parent &&
            GetWindowLongPtrW(child,GWLP_USERDATA)==reinterpret_cast<LONG_PTR>(this);
    }
    ~DesktopSurface() {
        try {layout.clear();if (target) target.Root(nullptr);} catch (...) {}
        root=nullptr;target=nullptr;
        if (owns(reinterpret_cast<HWND>(bar.window))) DestroyWindow(child);
    }
    void attach(Bar const& b,winrt::Windows::UI::Composition::Compositor const& compositor) {
        bar=b;
        auto parent=reinterpret_cast<HWND>(b.window);
        winrt::check_bool(GetWindowThreadProcessId(parent,nullptr)==GetCurrentThreadId());
        child=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_NOREDIRECTIONBITMAP,
            L"STATIC",L"",WS_CHILD|WS_DISABLED,0,0,1,1,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
        winrt::check_bool(child!=nullptr);
        SetWindowLongPtrW(child,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
        constexpr GUID iid{0x29e691fa,0x4567,0x4dca,{0xb3,0x19,0xd0,0xf2,0x07,0xeb,0x68,0x07}};
        winrt::com_ptr<DesktopInterop> api;
        winrt::check_hresult(compositor.as<::IUnknown>()->QueryInterface(iid,api.put_void()));
        winrt::check_hresult(api->CreateDesktopWindowTarget(child,TRUE,winrt::put_abi(target)));
        root=compositor.CreateContainerVisual();
        root.Clip(compositor.CreateInsetClip());
        target.Root(root);
    }
    void refine(std::vector<Section> const& measured,layout::Box offset,bool centered,bool isLight,
                std::shared_ptr<int> const& token) {
        exact=measured;
        for (auto& area:exact) {
            auto shift=layout::flow(offset,area.vertical);
            area.along+=shift.x;area.cross+=shift.y;
        }
        aligned=centered;light=isLight;observation=token;
    }
    bool paint(Bar const& b,double scale,bool centered,std::vector<Section> provisional,
               taskbar_ipc::Frame const& frame,bool systemLight) {
        if (!sameRect(b.client,bar.client,0) || scale!=dpiScale || aligned!=centered) observation.reset();
        bar=b;dpiScale=scale;
        const bool precise=!observation.expired();
        layout.pending=precise?exact:std::move(provisional);
        layout.first=firstRegion(b.index,centered);
        const auto w=static_cast<int>(b.client.width),h=static_cast<int>(b.client.height);
        root.Size({float(w/scale),float(h/scale)});
        root.Scale({float(scale),float(scale),1});
        const bool visible=layout.draw(root,precise?light:systemLight,frame);
        if (visible) updateClip(scale);
        RECT client{};
        GetClientRect(child,&client);
        if (client.right!=w || client.bottom!=h || !!IsWindowVisible(child)!=visible)
            winrt::check_bool(SetWindowPos(child,HWND_TOP,0,0,w,h,SWP_NOACTIVATE|
                (visible?SWP_SHOWWINDOW:SWP_HIDEWINDOW)));
        return visible;
    }
};
}

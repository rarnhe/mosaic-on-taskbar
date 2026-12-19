#pragma once
#include "../taskbar/native.h"
#include "../interface/transport.h"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.h>
#include "screen.h"
#include <array>
#include <memory>
#include <winrt/Windows.UI.Composition.Desktop.h>
namespace taskbar {
using Prepared=std::map<unsigned,taskbar_visual::PreparedScene>;
inline unsigned frameSeed(taskbar_ipc::Frame const& frame,unsigned slot) {
    return mosaic::mix((static_cast<unsigned>(frame.epoch.time_since_epoch().count()) ^
                        static_cast<unsigned>(frame.request))+slot);
}
struct RenderLayout {
    std::array<std::unique_ptr<taskbar_visual::Screen>,2> screens;
    std::vector<Section> pending;
    unsigned first=0,visibleMask=0;
    void clear() { screens={}; pending.clear(); first=visibleMask=0; }
    bool draw(winrt::Windows::UI::Composition::ContainerVisual const& root,bool light,
              taskbar_ipc::Frame const& frame,Prepared const* prepared=nullptr) {
        visibleMask=0;
        for (unsigned i=0;i<screens.size();++i) {
            auto& screen=screens[i];
            const auto& value=frame.at(first+i);
            if ((prepared && !prepared->contains(first+i)) || i>=pending.size() || value.empty() || pending[i].length<=0) {
                if (screen) screen->hide();
                continue;
            }
            if (!screen) screen=std::make_unique<taskbar_visual::Screen>(root);
            if (screen->draw(pending[i],value,light,frame.epoch,frameSeed(frame,first+i),
                    prepared?&prepared->at(first+i):nullptr))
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
inline constexpr wchar_t childClass[]=L"MosaicOnTaskbar.Surface.v3";
inline LRESULT CALLBACK surfaceProc(HWND h,UINT msg,WPARAM w,LPARAM l) noexcept {
    if (msg==WM_NCHITTEST) return HTTRANSPARENT;
    if (msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg==WM_ERASEBKGND) return 1;
    if (msg==WM_NCCREATE)
        SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(
            reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    if (msg==WM_NCDESTROY) SetWindowLongPtrW(h,GWLP_USERDATA,0);
    return DefWindowProcW(h,msg,w,l);
}
inline HWND createChild(Bar const& b,void* owner) {
    WNDCLASSW wc{};
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=childClass;
    wc.lpfnWndProc=surfaceProc;
    if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) winrt::throw_last_error();
    if (!validOwner(b)) throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE));
    // Match the parent's DPI mode for creation only. Never reparent an
    // existing top-level HWND or change the shell's styles or window proc.
    const auto context=GetWindowDpiAwarenessContext(window(b));
    const auto previous=SetThreadDpiAwarenessContext(context);
    winrt::check_bool(previous!=nullptr);
    auto child=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TRANSPARENT|WS_EX_NOREDIRECTIONBITMAP|WS_EX_NOPARENTNOTIFY,
        childClass,L"",WS_CHILD|WS_DISABLED,0,0,1,1,window(b),nullptr,wc.hInstance,owner);
    const auto error=GetLastError();
    SetThreadDpiAwarenessContext(previous);
    if (!child) throw winrt::hresult_error(error?HRESULT_FROM_WIN32(error):E_FAIL);
    return child;
}
struct DesktopSurface {
    HWND child{};
    winrt::Windows::UI::Composition::Desktop::DesktopWindowTarget target{nullptr};
    winrt::Windows::UI::Composition::ContainerVisual root{nullptr};
    RenderLayout layout;
    Bar bar{};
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
    bool ownsChild() const {
        return child && GetWindowThreadProcessId(child,nullptr)==GetCurrentThreadId() &&
            GetWindowLongPtrW(child,GWLP_USERDATA)==reinterpret_cast<LONG_PTR>(this);
    }
    bool owns(HWND parent) const {return ownsChild() && GetParent(child)==parent;}
    ~DesktopSurface() {
        try {layout.clear();if (target) target.Root(nullptr);} catch (...) {}
        root=nullptr;target=nullptr;
        if (ownsChild()) DestroyWindow(child);
    }
    void attach(Bar const& b,winrt::Windows::UI::Composition::Compositor const& compositor) {
        bar=b;
        child=createChild(b,this);
        if (!owns(window(b)) || !validOwner(b)) throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE));
        constexpr GUID iid{0x29e691fa,0x4567,0x4dca,{0xb3,0x19,0xd0,0xf2,0x07,0xeb,0x68,0x07}};
        winrt::com_ptr<DesktopInterop> api;
        winrt::check_hresult(compositor.as<::IUnknown>()->QueryInterface(iid,api.put_void()));
        winrt::check_hresult(api->CreateDesktopWindowTarget(child,TRUE,winrt::put_abi(target)));
        root=compositor.CreateContainerVisual();
        root.Clip(compositor.CreateInsetClip());
        target.Root(root);
    }
    bool paint(Bar const& b,double scale,bool centered,std::vector<Section> measured,
               taskbar_ipc::Frame const& frame,bool light,Prepared const* prepared=nullptr) {
        if (!owns(window(b)) || !validOwner(b)) throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE));
        bar=b;
        layout.pending=std::move(measured);
        layout.first=firstRegion(b.index,centered);
        const auto w=static_cast<int>(b.client.width),h=static_cast<int>(b.client.height);
        root.Size({float(w/scale),float(h/scale)});
        root.Scale({float(scale),float(scale),1});
        const bool visible=layout.draw(root,light,frame,prepared);
        if (!owns(window(b))) throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE));
        if (visible) updateClip(scale);
        RECT client{};
        GetClientRect(child,&client);
        const bool shown=(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)!=0;
        if (client.right!=w || client.bottom!=h || shown!=visible ||
            (visible && GetTopWindow(window(b))!=child))
            winrt::check_bool(SetWindowPos(child,HWND_TOP,0,0,w,h,SWP_NOACTIVATE|
                (visible?SWP_SHOWWINDOW:SWP_HIDEWINDOW)));
        return visible;
    }
};
}

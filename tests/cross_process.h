#pragma once
#include "../src/resident/hosts.h"
#include <iostream>

// The test binary alone can select these private parents. No production
// switch or environment variable can redirect the resident to a test HWND.
namespace fixture {
inline constexpr wchar_t barClass[]=L"MosaicOnTaskbar.TestParent";
inline int run(const char* arg) {
    using namespace launcher_cli;
    DWORD pid=std::stoul(arg);
    const wchar_t* slots[]={L"a·g",L"z",L"v",L"h",L"dd",L"hh"};
    auto cmd=parse(6,slots);
    return resident::singleInstance(cmd,[&] {
        winrt::handle parent{OpenProcess(SYNCHRONIZE,FALSE,pid)};
        if (!parent) return 10;
        return resident::serve(cmd,[&](resident::Hosts& hosts,taskbar_ipc::Frame const& frame) {
            if (WaitForSingleObject(parent.get(),0)!=WAIT_TIMEOUT) {
                PostQuitMessage(1);
                return;
            }
            std::vector<taskbar::Bar> bars;
            HWND h=nullptr;
            while ((h=FindWindowExW(nullptr,h,barClass,nullptr))) {
                auto bar=taskbar::readBar(h,pid,false);
                if (!bar) continue;
                bar->index=static_cast<unsigned>(bar->client.y/100);
                bars.push_back(*bar);
            }
            hosts.update(bars,true,false,frame);
        });
    });
}
template<class F> bool until(F done,DWORD limit=4000) {
    auto start=GetTickCount64();
    do {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (done()) return true;
        MsgWaitForMultipleObjectsEx(0,nullptr,10,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    } while (GetTickCount64()-start<limit);
    return false;
}
struct Process {
    winrt::handle handle;
    DWORD id{};
    explicit Process(std::wstring const& arg) {
        wchar_t exe[32768]{};
        GetModuleFileNameW(nullptr,exe,32768);
        std::wstring command=L"\""+std::wstring(exe)+L"\" "+arg;
        STARTUPINFOW startup{sizeof(STARTUPINFOW)};
        PROCESS_INFORMATION pi{};
        winrt::check_bool(CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                                       nullptr,nullptr,&startup,&pi));
        CloseHandle(pi.hThread);
        handle=winrt::handle{pi.hProcess};
        id=pi.dwProcessId;
    }
    bool finished() {
        if (!until([&]{return WaitForSingleObject(handle.get(),0)==WAIT_OBJECT_0;},6000)) return false;
        DWORD status{};
        return GetExitCodeProcess(handle.get(),&status) && !status;
    }
};
inline HWND makeBar(unsigned i) {
    auto instance=GetModuleHandleW(nullptr);
    HWND parent=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,barClass,L"",WS_POPUP|WS_VISIBLE,
        0,int(100*i),480,96,nullptr,nullptr,instance,nullptr);
    winrt::check_bool(parent!=nullptr);
    for (auto name:{L"Start",L"TrayNotifyWnd"}) {
        bool start=std::wstring_view(name)==L"Start";
        winrt::check_bool(CreateWindowExW(0,name,L"",WS_CHILD|WS_VISIBLE,
            start?180:420,0,48,96,parent,nullptr,instance,nullptr)!=nullptr);
    }
    return parent;
}
inline HWND surface(HWND h) {return FindWindowExW(h,nullptr,taskbar::childClass,nullptr);}
// Route through the fixture's hit test without moving the user's real cursor.
// Keep a log in the receiving parent or native button, never in the overlay.
inline std::vector<std::pair<HWND,UINT>> input;
inline LRESULT CALLBACK testProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if (msg==WM_RBUTTONUP || msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP ||
        (msg==WM_MOUSEMOVE && (w&MK_LBUTTON))) {
        input.emplace_back(h,msg);
        return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
inline int test() {
    using namespace taskbar_ipc;
    WNDCLASSW wc{};
    wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=testProc;
    for (auto name:{barClass,L"Start",L"TrayNotifyWnd"}) {
        wc.lpszClassName=name;
        winrt::check_bool(RegisterClassW(&wc)!=0);
    }
    HWND bars[]={makeBar(0),makeBar(1),makeBar(2)};
    winrt::handle started{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    ULONGLONG closing{};
    {
        watcher::Probe stalled;
        stalled.simulateHang(started.get());
        stalled.request({taskbar::readBar(bars[0],GetCurrentProcessId(),false).value()},true);
        if (WaitForSingleObject(started.get(),2000)!=WAIT_OBJECT_0) return 518;
        closing=GetTickCount64();
    }
    if (GetTickCount64()-closing>600) return 519;
    auto argument=L"resident "+std::to_wstring(GetCurrentProcessId());
    auto start=GetTickCount64();
    Process app(argument);
    auto ready=[&] {
        for (auto hwnd:bars) if (!IsWindowVisible(surface(hwnd))) return false;
        return true;
    };
    if (!until(ready,2000)) {std::cerr<<"Cross-process children not visible within 2s\n";return 501;}
    std::cout<<"Three cross-process child windows visible after "<<GetTickCount64()-start<<" ms\n";
    for (auto parent:bars) {
        HWND h=surface(parent);
        DWORD pid{};
        GetWindowThreadProcessId(h,&pid);
        auto style=GetWindowLongPtrW(h,GWL_STYLE);
        auto ex=GetWindowLongPtrW(h,GWL_EXSTYLE);
        if (pid!=app.id || pid==GetCurrentProcessId() || GetParent(h)!=parent ||
            !(style&WS_CHILD) || !(style&WS_DISABLED) || (style&WS_POPUP) ||
            !(ex&WS_EX_NOACTIVATE) || !(ex&WS_EX_TRANSPARENT) || (ex&WS_EX_TOPMOST)) return 502;
        auto region=CreateRectRgn(0,0,0,0);
        bool clipped=GetWindowRgn(h,region)!=ERROR && PtInRegion(region,30,10) &&
            !PtInRegion(region,200,10) && PtInRegion(region,330,10) && !PtInRegion(region,430,10);
        DeleteObject(region);
        if (!clipped) return 503;
        DWORD_PTR answer{};
        if (!SendMessageTimeoutW(h,WM_NCHITTEST,0,0,SMTO_ABORTIFHUNG,500,&answer) ||
            static_cast<LRESULT>(answer)!=HTTRANSPARENT) return 511;
        if (!SendMessageTimeoutW(h,WM_MOUSEACTIVATE,0,0,SMTO_ABORTIFHUNG,500,&answer) ||
            answer!=MA_NOACTIVATE) return 512;
        auto hit=[&](int x) {
            return ChildWindowFromPointEx(parent,{x,10},CWP_SKIPDISABLED|CWP_SKIPINVISIBLE|CWP_SKIPTRANSPARENT);
        };
        if (hit(30)!=parent || hit(200)!=FindWindowExW(parent,nullptr,L"Start",nullptr) ||
            hit(430)!=FindWindowExW(parent,nullptr,L"TrayNotifyWnd",nullptr)) return 513;
        auto button=hit(200);
        input.clear();
        SendMessageW(hit(30),WM_RBUTTONUP,0,MAKELPARAM(30,10));
        SendMessageW(button,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(20,10));
        SendMessageW(hit(210),WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(30,10));
        SendMessageW(hit(210),WM_LBUTTONUP,0,MAKELPARAM(30,10));
        const std::vector<std::pair<HWND,UINT>> expected{{parent,WM_RBUTTONUP},
            {button,WM_LBUTTONDOWN},{button,WM_MOUSEMOVE},{button,WM_LBUTTONUP}};
        if (input!=expected) return 520;
    }
    winrt::handle signal{CreateEventW(nullptr,TRUE,FALSE,L"Local\\Mosaic.Test.Slow")};
    if (!signal || sendSlots(app.id,{{Mode::mosaic,L"slow-fixture",L""}})!=SendResult::accepted ||
        !until([&]{return WaitForSingleObject(signal.get(),0)==WAIT_OBJECT_0;})) return 514;
    for (auto h:bars) {
        DWORD_PTR reply{};
        if (!SendMessageTimeoutW(surface(h),WM_NCHITTEST,0,0,SMTO_ABORTIFHUNG,300,&reply) ||
            static_cast<LRESULT>(reply)!=HTTRANSPARENT) return 515;
    }
    if (sendSlots(app.id,{{},{},{Mode::mosaic,L"B",L""}})!=SendResult::accepted ||
        !until([&]{return !IsWindowVisible(surface(bars[0])) && IsWindowVisible(surface(bars[1])) &&
            !IsWindowVisible(surface(bars[2]));})) return 504;
    auto old=surface(bars[1]);
    ShowWindow(bars[1],SW_HIDE);
    if (!until([&]{return !surface(bars[1]);})) return 516;
    ShowWindow(bars[1],SW_SHOWNOACTIVATE);
    if (!until([&]{return IsWindowVisible(surface(bars[1]));})) return 517;
    old=surface(bars[1]);
    DestroyWindow(bars[1]);
    bars[1]=makeBar(1);
    if (!until([&]{return !IsWindow(old) && IsWindowVisible(surface(bars[1]));})) return 505;
    if (sendSlots(app.id,{{}})!=SendResult::accepted ||
        !until([&]{return !surface(bars[0]) && !surface(bars[1]) && !surface(bars[2]);})) return 506;
    Process again(argument);
    if (!again.finished() || !until(ready)) return 507;
    if (!findEndpoint(app.id) || findEndpoint(again.id)) return 508;
    Process stop(L"stop");
    if (!stop.finished() || !app.finished() || findEndpoint(app.id)) return 509;
    for (auto parent:bars) {
        if (surface(parent) || !IsWindow(parent)) return 510;
        DestroyWindow(parent);
    }
    return 0;
}
}

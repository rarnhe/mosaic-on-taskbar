#pragma once
#include "../launcher/arguments.h"
#include <winrt/base.h>
#include <algorithm>

namespace resident {
inline thread_local bool needsTicks=false;
// Process all rendering outside the WM_COPYDATA call. A nested dispatch from
// COM or a child-window operation cannot re-enter the renderer.
class Receiver {
    static constexpr UINT refresh=WM_APP+1;
    HWND hwnd{};
    bool closing=false,scheduled=false,polling=false;
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) noexcept {
        if (msg==WM_NCCREATE) {
            auto p=reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams;
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(p));
        }
        auto self=reinterpret_cast<Receiver*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if (self && msg==WM_COPYDATA) {
            try {
                if (self->closing || !self->text.receive(reinterpret_cast<COPYDATASTRUCT const*>(l))) return 0;
                // The timer also covers a refresh consumed by a nested COM pump.
                if (!self->polling) self->polling=SetTimer(h,1,100,nullptr)!=0;
                if (!self->scheduled) self->scheduled=PostMessageW(h,refresh,0,0)!=FALSE;
                return 1;
            } catch (...) {return 0;}
        }
        if (self && msg==WM_CLOSE) {
            self->closing=true;
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(h,msg,w,l);
    }
public:
    taskbar_ipc::TextState text;
    Receiver()=default;
    Receiver(Receiver const&)=delete;
    void open(launcher_cli::Command const& command) {
        auto initial=taskbar_ipc::encodeSlots(command.action==launcher_cli::Action::startup?
            std::vector<taskbar_ipc::Display>{{}}:command.slots);
        COPYDATASTRUCT data{taskbar_ipc::slotsMessage,static_cast<DWORD>(initial.size()),initial.data()};
        if (!text.receive(&data)) throw winrt::hresult_invalid_argument();
        WNDCLASSW wc{};
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=taskbar_ipc::windowClass;
        wc.lpfnWndProc=proc;
        if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) winrt::throw_last_error();
        hwnd=CreateWindowExW(0,wc.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,wc.hInstance,this);
        winrt::check_bool(hwnd!=nullptr);
        polling=SetTimer(hwnd,1,100,nullptr)!=0;
        winrt::check_bool(polling);
    }
    template<class Tick> int pump(Tick tick) {
        auto render=[&] {
            auto snapshot=text.frame();
            scheduled=false;
            needsTicks=false;
            tick(*snapshot);
            if (polling) SetTimer(hwnd,1,needsTicks?100:1200,nullptr);
            // Leave only the message window alive when the screen is clear.
            if (snapshot==text.frame() && std::none_of(snapshot->slots.begin(),snapshot->slots.end(),
                    [](auto const& d){return !d.empty();})) {
                KillTimer(hwnd,1);
                polling=false;
            }
        };
        render();
        MSG msg{};
        int result;
        while ((result=GetMessageW(&msg,nullptr,0,0))>0) {
            if (!msg.hwnd && msg.message==WM_APP+73) {
                if (polling) SetTimer(hwnd,1,40,nullptr);
                continue;
            }
            if ((!msg.hwnd && msg.message==WM_APP+72 && polling) ||
                (msg.hwnd==hwnd && (msg.message==refresh || msg.message==WM_TIMER))) {
                if (!closing) render();
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return result<0?1:0;
    }
    ~Receiver() {
        if (hwnd) {
            KillTimer(hwnd,1);
            DestroyWindow(hwnd);
        }
    }
};

// A single resident per interactive session. Check the executable path before
// forwarding any text to a message-only window, including during a startup race.
#ifdef TASKBAR_TEST_HOST
inline constexpr auto mutexName=L"Local\\MosaicOnTaskbar.Test.v3";
#else
inline constexpr auto mutexName=L"Local\\MosaicOnTaskbar.Resident.v3";
#endif
inline bool sameImage(HANDLE process) {
    std::wstring own(32768,0),other(32768,0);
    DWORD len=static_cast<DWORD>(other.size());
    DWORD n=GetModuleFileNameW(nullptr,own.data(),len);
    return n && n<len && QueryFullProcessImageNameW(process,0,other.data(),&len) &&
        CompareStringOrdinal(own.data(),n,other.data(),len,TRUE)==CSTR_EQUAL;
}
template<class Run> int singleInstance(launcher_cli::Command const& command,Run run) {
    winrt::handle mutex{CreateMutexW(nullptr,FALSE,mutexName)};
    if (!mutex) return 1;
    auto start=GetTickCount64();
    const bool stop=command.action==launcher_cli::Action::stop;
    for (;;) {
        const auto wait=WaitForSingleObject(mutex.get(),0);
        if (wait==WAIT_OBJECT_0 || wait==WAIT_ABANDONED) {
            struct Release {HANDLE h;~Release(){ReleaseMutex(h);}} release{mutex.get()};
            return stop?0:run();
        }
        if (wait!=WAIT_TIMEOUT || GetTickCount64()-start>=3000) return 3;
        HWND h=nullptr;
        while ((h=FindWindowExW(HWND_MESSAGE,h,taskbar_ipc::windowClass,nullptr))) {
            DWORD pid{};
            if (!GetWindowThreadProcessId(h,&pid)) continue;
            winrt::handle owner{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid)};
            if (!owner || !sameImage(owner.get())) continue;
            if (stop)
                return PostMessageW(h,WM_CLOSE,0,0) && WaitForSingleObject(owner.get(),5000)==WAIT_OBJECT_0?0:3;
            return launcher_cli::send(pid,command)==taskbar_ipc::SendResult::accepted?0:4;
        }
        Sleep(20); // The winning instance may still be initializing its dispatcher.
    }
}
}

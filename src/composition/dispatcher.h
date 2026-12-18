#pragma once
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>

namespace taskbar_visual {
// Use the CoreMessaging ABI even on MinGW versions missing DispatcherQueue.h.
class Dispatcher {
    winrt::Windows::System::DispatcherQueueController queue{nullptr};
public:
    Dispatcher() {
        struct Options {DWORD size,thread,apartment;};
        using Create=HRESULT(WINAPI*)(Options,void**);
        static auto module=LoadLibraryExW(L"CoreMessaging.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto create=module?reinterpret_cast<Create>(GetProcAddress(module,"CreateDispatcherQueueController")):nullptr;
        if (!create) winrt::throw_last_error();
        constexpr DWORD currentThread=2,sta=2;
        winrt::check_hresult(create({sizeof(Options),currentThread,sta},winrt::put_abi(queue)));
    }
    Dispatcher(Dispatcher const&)=delete;
    ~Dispatcher() noexcept {
        try {
            auto shutdown=queue.ShutdownQueueAsync();
            while (shutdown.Status()==winrt::Windows::Foundation::AsyncStatus::Started) {
                MsgWaitForMultipleObjectsEx(0,nullptr,20,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                MSG msg{};
                while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
        } catch (...) {}
    }
};
}

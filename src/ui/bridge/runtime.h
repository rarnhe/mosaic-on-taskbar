#pragma once
#include "../../interface/transport.h"
#include "../taskbar/native.h"
// Native site lifecycle; not an external unload command.
#include <set>
#include <winrt/Windows.Foundation.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace bridge {
using taskbar_ipc::windowClass;
// One receiver for all subscriptions to this DLL. Its MTA worker can wait for
// individual XAML apartments without blocking any of their message pumps.
class Runtime : public std::enable_shared_from_this<Runtime> {
public:
    using Action=std::function<winrt::Windows::Foundation::IAsyncAction()>;
    static std::shared_ptr<Runtime> subscribe(uintptr_t key) {
        std::lock_guard lock(mutex);
        auto active=current.lock();
        if (!active || active->retired) {
            active=std::make_shared<Runtime>();
            active->start();
            current=active;
        }
        if (active->closing) throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_BUSY));
        active->sites.insert(key);
        return active;
    }
    taskbar::Lifecycle taskbars;
    bool stopping() const { return closing.load(); }
    std::wstring displayText() const { return text.snapshot(); }
    std::shared_ptr<const taskbar_ipc::Frame> frame() const { return text.frame(); }
    taskbar_ipc::Display display() const { return text.display(); }
    bool trackUi(uintptr_t dispatcher, std::weak_ptr<void> owner, Action clear) {
        std::lock_guard lock(mutex);
        if (closing) return false;
        dispatchers.try_emplace(dispatcher,Registration{std::move(clear),std::move(owner)});
        return true;
    }
    void forget(uintptr_t key, bool closeWhenEmpty) {
        std::lock_guard lock(mutex);
        sites.erase(key);
        if (sites.empty() && closeWhenEmpty && !closing.exchange(true))
            PostThreadMessageW(GetWindowThreadProcessId(window,nullptr),siteEnded,0,0);
    }
private:
    struct Registration {
        Action close;
        std::optional<std::weak_ptr<void>> owner;
        bool expired() const { return owner && owner->expired(); }
    };
    using Actions=std::map<uintptr_t,Registration>;
    inline static std::mutex classMutex;
    inline static std::mutex mutex;
    inline static std::weak_ptr<Runtime> current;
    static constexpr UINT siteEnded=WM_APP+49;
    std::set<uintptr_t> sites;
    Actions dispatchers;
    taskbar_ipc::TextState text;
    std::atomic_bool closing=false;
    bool retired=false;
    HWND window=nullptr;

    static LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) noexcept {
        if (msg==WM_NCCREATE) {
            auto create=reinterpret_cast<CREATESTRUCTW*>(l);
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        if (msg==WM_COPYDATA) {
            auto runtime=reinterpret_cast<Runtime*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
            try {
                return runtime && !runtime->stopping() &&
                    runtime->text.receive(reinterpret_cast<COPYDATASTRUCT const*>(l)) ? 1 : 0;
            } catch (...) { return 0; }
        }
        // The receiver lives with its native site, not an external close command.
        if (msg==WM_CLOSE) return 0;
        return DefWindowProcW(hwnd,msg,w,l);
    }
    void refreshTaskbars() noexcept {
        // Keep the receiver and its last snapshot alive on allocation failure.
        try { taskbars.refresh(taskbar::nativeBars()); }
        catch (...) { OutputDebugStringW(L"MosaicTaskbar: native refresh failed\n"); }
    }
    void start() {
        std::promise<HWND> ready;
        auto opened=ready.get_future();
        std::thread([self=shared_from_this(),ready=std::move(ready)]() mutable {
            HMODULE module{};
            HWND hwnd=nullptr;
            bool initialized=false;
            try {
                winrt::init_apartment(winrt::apartment_type::multi_threaded);
                initialized=true;
                winrt::check_bool(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&windowProc),&module));
                {
                    std::lock_guard classLock(classMutex);
                    WNDCLASSW wc{};
                    wc.hInstance=module; wc.lpfnWndProc=windowProc; wc.lpszClassName=windowClass;
                    if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) winrt::throw_last_error();
                    hwnd=CreateWindowExW(0,windowClass,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,module,self.get());
                    winrt::check_bool(hwnd!=nullptr);
                }
                // Native discovery is independent of the lifetime of any XAML tree.
                const auto sweep=SetTimer(hwnd,1,200,nullptr);
                winrt::check_bool(sweep!=0);
                ready.set_value(hwnd);
                self->refreshTaskbars();
                MSG msg{};
                UINT_PTR retry=0;
                while (GetMessageW(&msg,nullptr,0,0)>0) {
                    if (msg.hwnd==hwnd && msg.message==WM_TIMER && msg.wParam==sweep) {
                        if (!self->closing) self->refreshTaskbars();
                        continue;
                    }
                    if (!msg.hwnd && self->closing &&
                        (msg.message==siteEnded || (retry && msg.message==WM_TIMER && msg.wParam==retry))) {
                        if (self->clean()) {if (retry) KillTimer(nullptr,retry);break;}
                        if (!retry) retry=SetTimer(nullptr,0,250,nullptr);
                    } else DispatchMessageW(&msg);
                }
            } catch (...) {
                try { ready.set_exception(std::current_exception()); } catch (std::future_error const&) {}
            }
            {
                std::lock_guard classLock(classMutex);
                if (hwnd && GetWindowThreadProcessId(hwnd,nullptr)==GetCurrentThreadId()) DestroyWindow(hwnd);
                if (module) UnregisterClassW(windowClass,module);
            }
            if (initialized) winrt::uninit_apartment();
        }).detach();
        window=opened.get();
    }
    void drain(Actions& registered) {
        Actions pending;
        { std::lock_guard lock(mutex); pending=registered; }
        for (auto const& [key,registration] : pending) {
            if (!registration.expired()) {
                try { registration.close().get(); }
                catch (...) { if (!registration.expired()) continue; }
            }
            std::lock_guard lock(mutex);
            registered.erase(key);
        }
    }
    bool clean() {
        closing=true;
        drain(dispatchers);
        std::lock_guard lock(mutex);
        if (!sites.empty() || !dispatchers.empty()) return false;
        retired=true;
        return true;
    }
};
}

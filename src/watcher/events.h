#pragma once
#include "../taskbar/native.h"

namespace watcher {
// OUTOFCONTEXT callbacks run on the registering message pump. Only enqueue
// a wake-up. Never enumerate windows or run COM from a reentrant callback.
class Events {
    HWINEVENTHOOK hook{};
    DWORD process{};
    std::vector<HWND> roots;
    inline static thread_local Events* active=nullptr;
    static void CALLBACK event(HWINEVENTHOOK h,DWORD kind,HWND hwnd,LONG,LONG,DWORD,DWORD) noexcept {
        auto self=active;
        if (!self || self->hook!=h || !hwnd || self->queued) return;
        if (kind>EVENT_OBJECT_REORDER && kind!=EVENT_OBJECT_LOCATIONCHANGE &&
            kind!=EVENT_OBJECT_STATECHANGE) return;
        auto root=GetAncestor(hwnd,GA_ROOT);
        if (std::find(self->roots.begin(),self->roots.end(),root)==self->roots.end() &&
            std::find(self->roots.begin(),self->roots.end(),hwnd)==self->roots.end()) return;
        self->queued=PostThreadMessageW(GetCurrentThreadId(),WM_APP+73,0,0)!=FALSE;
    }
    bool queued=false;
public:
    bool pending() const {return queued;}
    void watch(std::vector<taskbar::Bar> const& bars) {
        queued=false;
        roots.clear();
        for (auto const& b:bars) roots.push_back(taskbar::window(b));
        auto pid=bars.empty()?0:bars.front().process;
        if (pid==process && hook) return;
        if (hook) UnhookWinEvent(hook);
        active=this;
        process=pid;
        hook=pid?SetWinEventHook(EVENT_OBJECT_CREATE,EVENT_OBJECT_LOCATIONCHANGE,nullptr,event,
            pid,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS):nullptr;
    }
    ~Events() {active=nullptr;if (hook) UnhookWinEvent(hook);}
};
}

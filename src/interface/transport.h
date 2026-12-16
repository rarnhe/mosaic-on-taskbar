#pragma once
#include "protocol.h"
#include <mutex>
#include <chrono>
#include <utility>

namespace taskbar_ipc {
struct Frame {
    Display content;
    std::chrono::steady_clock::time_point epoch{};
};
class TextState {
    mutable std::mutex mutex;
    Display value;
    std::chrono::steady_clock::time_point epoch{};
public:
    Frame frame() const {
        std::lock_guard lock(mutex);
        return {value,epoch};
    }
    std::wstring snapshot() const {
        std::lock_guard lock(mutex);
        return value.title;
    }
    Display display() const {
        std::lock_guard lock(mutex);
        return value;
    }
    bool receive(COPYDATASTRUCT const* data) {
        auto parsed=decode(data);
        if (!parsed) return false;
        auto decoded=std::move(*parsed);
        std::lock_guard lock(mutex);
        if (value!=decoded) epoch=std::chrono::steady_clock::now();
        value=std::move(decoded);
        return true;
    }
};
enum class SendResult { accepted, absent, rejected, startupFailed };
inline DWORD taskbarPid() {
    DWORD pid{};
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&pid);
    return pid;
}
inline HWND findEndpoint(DWORD ownerPid) {
    if (!ownerPid) return nullptr;
    HWND after=nullptr;
    while ((after=FindWindowExW(HWND_MESSAGE,after,windowClass,nullptr))!=nullptr) {
        DWORD pid{};
        GetWindowThreadProcessId(after,&pid);
        if (pid==ownerPid) return after;
    }
    return nullptr;
}
// Retry only absence. A rejected message might already have reached an older
// or busy receiver; do not attach another DLL or replay it in that case.
template<class Send,class Start>
SendResult deliverWithStartup(Send send,Start start,DWORD timeoutMs=5000,DWORD pollMs=50) {
    auto result=send();
    if (result!=SendResult::absent) return result;
    if (!start()) return SendResult::startupFailed;
    const auto began=GetTickCount64();
    for (;;) {
        result=send();
        if (result!=SendResult::absent) return result;
        const auto elapsed=GetTickCount64()-began;
        if (elapsed>=timeoutMs) return SendResult::absent;
        const auto remaining=static_cast<DWORD>(timeoutMs-elapsed);
        Sleep(pollMs && pollMs<remaining ? pollMs : remaining);
    }
}
inline SendResult sendPayload(DWORD ownerPid,COPYDATASTRUCT& data) {
    if (!ownerPid) return SendResult::rejected;
    HWND after=nullptr;
    while ((after=FindWindowExW(HWND_MESSAGE,after,windowClass,nullptr))!=nullptr) {
        DWORD pid{};
        GetWindowThreadProcessId(after,&pid);
        if (pid!=ownerPid) continue;
        DWORD_PTR result{};
        const auto ok=SendMessageTimeoutW(after,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&data),
            SMTO_BLOCK|SMTO_ABORTIFHUNG,2000,&result);
        return ok && result==1 ? SendResult::accepted : SendResult::rejected;
    }
    return SendResult::absent;
}
inline SendResult sendPacket(DWORD ownerPid,Display const& value) {
    auto payload=encodePacket(value);
    if (payload.empty()) return SendResult::rejected;
    COPYDATASTRUCT data{packetMessage,static_cast<DWORD>(payload.size()),payload.data()};
    return sendPayload(ownerPid,data);
}
inline SendResult sendToProcess(DWORD ownerPid,std::wstring_view text) {
    if (!valid(text)) return SendResult::rejected;
    return sendPacket(ownerPid,text.empty()?Display{}:Display{Mode::normal,std::wstring(text),L""});
}
inline SendResult sendDisplay(DWORD ownerPid,Display const& d) {
    if (!validDisplay(d)) return SendResult::rejected;
    return sendPacket(ownerPid,d);
}
inline SendResult sendDisplay(Display const& d) {
    const auto pid=taskbarPid();
    return pid ? sendDisplay(pid,d) : SendResult::absent;
}
inline SendResult sendToTaskbar(std::wstring_view text) {
    const auto pid=taskbarPid();
    return pid ? sendToProcess(pid,text) : SendResult::absent;
}
}

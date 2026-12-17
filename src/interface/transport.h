#pragma once
#include "protocol.h"
#include <mutex>
#include <chrono>
#include <utility>

namespace taskbar_ipc {
// Coordinates identify the monitor only. Layout never depends on them.
struct Target {
    uint32_t region=0; // 0 = automatic, otherwise a one-based logical slot
    long left=0,top=0;
};
inline Target foregroundTarget() {
    auto window=GetForegroundWindow();
    auto monitor=window?MonitorFromWindow(window,MONITOR_DEFAULTTONULL):nullptr;
    POINT cursor{};
    if (!monitor && GetCursorPos(&cursor)) monitor=MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};info.cbSize=sizeof(info);
    if (monitor && GetMonitorInfoW(monitor,&info))
        return {0,info.rcMonitor.left,info.rcMonitor.top};
    return {};
}
// Routed envelope v1: three LE words followed by a complete versioned packet.
inline constexpr ULONG_PTR routedMessage=0x3152544d; // MTR1
inline std::vector<uint8_t> routedPacket(Display const& value,Target target) {
    auto payload=encodePacket(value);
    if (payload.empty() || value.empty()) return {};
    std::vector<uint8_t> bytes;
    put32(bytes,target.region);
    put32(bytes,static_cast<uint32_t>(target.left));
    put32(bytes,static_cast<uint32_t>(target.top));
    bytes.insert(bytes.end(),payload.begin(),payload.end());
    return bytes;
}
struct Frame {
    Display content;
    std::chrono::steady_clock::time_point epoch{};
    Target target{};
    uint64_t request=0;
};
class TextState {
    mutable std::mutex mutex;
    Display value;
    std::chrono::steady_clock::time_point epoch{};
    Target target{};
    uint64_t request=0;
public:
    Frame frame() const {
        std::lock_guard lock(mutex);
        return {value,epoch,target,request};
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
        Target destination;
        std::optional<Display> parsed;
        if (data && data->dwData==routedMessage) {
            if (!data->lpData || data->cbData<12) return false;
            std::span<const uint8_t> bytes(static_cast<const uint8_t*>(data->lpData),data->cbData);
            destination={get32(bytes,0),static_cast<int32_t>(get32(bytes,4)),static_cast<int32_t>(get32(bytes,8))};
            parsed=decodePacket(bytes.subspan(12));
            if (!parsed || parsed->empty()) return false;
        } else {
            parsed=decode(data);
            if (parsed && !parsed->empty()) destination=foregroundTarget();
        }
        if (!parsed) return false;
        auto decoded=std::move(*parsed);
        std::lock_guard lock(mutex);
        epoch=std::chrono::steady_clock::now();
        target=destination;
        ++request;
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
inline SendResult sendRouted(DWORD ownerPid,Display const& value,Target target) {
    auto payload=routedPacket(value,target);
    if (payload.empty()) return SendResult::rejected;
    COPYDATASTRUCT data{routedMessage,static_cast<DWORD>(payload.size()),payload.data()};
    return sendPayload(ownerPid,data);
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

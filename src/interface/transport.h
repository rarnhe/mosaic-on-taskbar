#pragma once
#include "protocol.h"
#include <mutex>
#include <memory>
#include <chrono>
#include <utility>

namespace taskbar_ipc {
// MTS1: LE count followed by length-prefixed MTB2 packets. Clear is
// positional here. Publish the entire snapshot only after validating it.
inline constexpr ULONG_PTR slotsMessage=0x3153544d;
// Same payload with an explicit per-request compatibility opt-in.
// Old endpoints reject this tag instead of silently discarding the switch.
inline constexpr ULONG_PTR eliminationSlotsMessage=0x3253544d;
inline constexpr size_t maxSlots=32768,maxBatchBytes=1024*1024;
inline std::vector<uint8_t> encodeSlots(std::vector<Display> const& slots) {
    if (slots.empty() || slots.size()>maxSlots) return {};
    std::vector<uint8_t> bytes;
    put32(bytes,static_cast<uint32_t>(slots.size()));
    for (auto const& item:slots) {
        auto packet=encodePacket(item);
        if (packet.empty() || bytes.size()+4+packet.size()>maxBatchBytes) return {};
        put32(bytes,static_cast<uint32_t>(packet.size()));
        bytes.insert(bytes.end(),packet.begin(),packet.end());
    }
    return bytes;
}
inline std::optional<std::vector<Display>> decodeSlots(std::span<const uint8_t> bytes) {
    if (bytes.size()<4 || bytes.size()>maxBatchBytes) return {};
    auto count=get32(bytes,0);
    bytes=bytes.subspan(4);
    if (!count || count>maxSlots || count>bytes.size()/(4+headerBytes)) return {};
    std::vector<Display> result;
    result.reserve(count);
    while (count--) {
        if (bytes.size()<4) return {};
        auto length=get32(bytes,0);
        bytes=bytes.subspan(4);
        if (length>bytes.size()) return {};
        auto item=decodePacket(bytes.first(length));
        if (!item) return {};
        result.push_back(std::move(*item));
        bytes=bytes.subspan(length);
    }
    if (!bytes.empty()) return {};
    return result;
}
struct Frame {
    std::vector<Display> slots;
    std::chrono::steady_clock::time_point epoch{};
    uint64_t request=0;
    bool allowElimination=false;
    Display const& at(size_t number) const {
        static const Display empty{};
        return number && number<=slots.size()?slots[number-1]:empty;
    }
};
class TextState {
    mutable std::mutex mutex;
    std::shared_ptr<const Frame> current=std::make_shared<Frame>();
public:
    std::shared_ptr<const Frame> frame() const {
        std::lock_guard lock(mutex);
        return current;
    }
    std::wstring snapshot() const {return frame()->at(1).title;}
    Display display() const {return frame()->at(1);}
    bool receive(COPYDATASTRUCT const* data) {
        if (!data || !data->lpData) return false;
        auto next=std::make_shared<Frame>();
        if (data->dwData==slotsMessage || data->dwData==eliminationSlotsMessage) {
            next->allowElimination=data->dwData==eliminationSlotsMessage;
            auto items=decodeSlots({static_cast<const uint8_t*>(data->lpData),data->cbData});
            if (!items) return false;
            next->slots=std::move(*items);
        } else {
            auto item=decode(data);
            if (!item) return false;
            if (!item->empty()) next->slots.push_back(std::move(*item));
        }
        std::lock_guard lock(mutex);
        next->epoch=std::chrono::steady_clock::now();
        next->request=current->request+1;
        current=std::move(next);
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
inline SendResult sendSlots(DWORD ownerPid,std::vector<Display> const& slots,bool allowElimination=false) {
    auto payload=encodeSlots(slots);
    if (payload.empty()) return SendResult::rejected;
    COPYDATASTRUCT data{allowElimination?eliminationSlotsMessage:slotsMessage,static_cast<DWORD>(payload.size()),payload.data()};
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

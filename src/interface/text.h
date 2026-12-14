#pragma once
#include <windows.h>
#include <string>
#include <string_view>
#include <mutex>
#include <map>
#include <cstddef>
#include <cstring>
#include <utility>

inline constexpr wchar_t Greeting[]=L"你好。";

namespace weather_ipc {
inline constexpr wchar_t windowClass[]=L"MosaicOnTaskbar.Display.v1";
inline constexpr ULONG_PTR textMessage=0x57535431; // WST1
inline constexpr ULONG_PTR displayMessage=0x57535432; // WST2

inline constexpr ULONG_PTR monitorMessage=0x57535433; // WST3: display number + WST2
inline constexpr size_t maxUnits=512; // UTF-16 code units, excluding terminator

inline bool valid(std::wstring_view value) {
    if (value.size()>maxUnits) return false;
    for (size_t i=0;i<value.size();++i) {
        const auto c=static_cast<unsigned>(value[i]);
        if (c<32 || (c>=0x7f && c<=0x9f)) return false;
        if (c>=0xd800 && c<=0xdbff) {
            if (++i==value.size()) return false;
            const auto low=static_cast<unsigned>(value[i]);
            if (low<0xdc00 || low>0xdfff) return false;
        } else if (c>=0xdc00 && c<=0xdfff) return false;
    }
    return true;
}
// nativeText is internal (default/WST1); WST2 wire codes remain 1 and 2.
enum class Mode : wchar_t { nativeText=0, normal=1, mosaic=2 };
struct Display {
    Mode mode=Mode::nativeText;
    std::wstring title, message;
    bool empty() const { return title.empty() && message.empty(); }
    bool operator==(Display const&) const = default;
};
inline bool validDisplay(Display const& d) {
    return (d.mode==Mode::normal || d.mode==Mode::mosaic) &&
        valid(d.title) && valid(d.message) && (d.mode!=Mode::mosaic || d.message.empty());
}
class TextState {
    mutable std::mutex mutex;
    Display value;
    std::map<unsigned,Display> overrides;
public:
    std::wstring snapshot() const {
        std::lock_guard lock(mutex);
        return value.title;
    }
    Display display(unsigned monitor=0) const {
        std::lock_guard lock(mutex);
        auto it=overrides.find(monitor);
        return it==overrides.end()?value:it->second;
    }
    bool receive(COPYDATASTRUCT const* data) {
        if (!data || !data->lpData || data->cbData<sizeof(wchar_t) ||
            data->cbData>(2*maxUnits+4)*sizeof(wchar_t) || data->cbData%sizeof(wchar_t)) return false;
        std::wstring next(data->cbData/sizeof(wchar_t),L'\0');
        std::memcpy(next.data(),data->lpData,data->cbData);
        if (next.back()!=L'\0') return false;
        Display decoded;
        unsigned monitor=0;
        if (data->dwData==monitorMessage) {
            monitor=next.front();
            if (!monitor || monitor>999) return false;
            next.erase(0,1);
        }
        if (data->dwData==textMessage) {
            next.pop_back();
            if (!valid(next)) return false;
            decoded.title=std::move(next);
        } else if (data->dwData==displayMessage || monitor) {
            if (next.size()<3) return false;
            decoded.mode=static_cast<Mode>(next[0]);
            const auto split=next.find(L'\0',1);
            if (split==std::wstring::npos || split==next.size()-1) return false;
            decoded.title=next.substr(1,split-1);
            decoded.message=next.substr(split+1,next.size()-split-2);
            if (!validDisplay(decoded)) return false;
        } else return false;
        std::lock_guard lock(mutex);
        if (monitor) overrides[monitor]=std::move(decoded);
        else { overrides.clear();value=std::move(decoded); }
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
inline SendResult sendToProcess(DWORD ownerPid,std::wstring_view text) {
    if (!valid(text)) return SendResult::rejected;
    std::wstring payload(text);
    COPYDATASTRUCT data{textMessage,static_cast<DWORD>((payload.size()+1)*sizeof(wchar_t)),payload.data()};
    return sendPayload(ownerPid,data);
}
inline SendResult sendDisplay(DWORD ownerPid,Display const& d,unsigned monitor=0) {
    if (monitor>999) return SendResult::rejected;
    if (!validDisplay(d)) return SendResult::rejected;
    std::wstring payload(1,static_cast<wchar_t>(d.mode));
    payload+=d.title; payload+=L'\0'; payload+=d.message;
    if (monitor) payload.insert(payload.begin(),static_cast<wchar_t>(monitor));
    COPYDATASTRUCT data{monitor?monitorMessage:displayMessage,static_cast<DWORD>((payload.size()+1)*sizeof(wchar_t)),payload.data()};
    return sendPayload(ownerPid,data);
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

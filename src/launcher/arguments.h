#pragma once
#include "../interface/text.h"

namespace launcher_cli {
enum class Action { startup, selfTest, display, usage, invalid };
struct Command {
    Action action=Action::usage;
    weather_ipc::Display value{};
    unsigned monitor=0;
};
// count excludes argv[0]. Windows has already parsed quotes; an empty
// quoted argument still counts. Reserve leading -- for control options.
inline Command parse(int count,wchar_t const* const* args) {
    using namespace weather_ipc;
    if (count>=2 && std::wstring_view(args[0])==L"--monitor") {
        std::wstring_view number=args[1];
        if (number.empty() || number.size()>3 || count>4 || number.front()==L'0') return {};
        unsigned id=0;
        for (auto c:number) {
            if (c<L'0' || c>L'9') return {};
            id=id*10+(c-L'0');
        }
        if (count>=3 && std::wstring_view(args[2]).starts_with(L"--")) return {};
        auto result=parse(count-2,args+2);
        result.monitor=id;
        return result;
    }
    if (count==0) return {Action::startup};
    if (count<0 || count>2) return {};
    const std::wstring_view first=args[0];
    if (first==L"--self-test" && count==1) return {Action::selfTest};
    if (first.starts_with(L"--")) return {};
    Display value{count==1?Mode::mosaic:Mode::normal,std::wstring(first),
                  count==2?std::wstring(args[1]):std::wstring{}};
    if (value.empty()) return {Action::startup};
    return {validDisplay(value)?Action::display:Action::invalid,std::move(value)};
}
// Startup and explicit empty arguments send the same clear message. Do not
// merely probe the endpoint: a previous display must also be removed.
inline weather_ipc::SendResult send(DWORD pid,Command const& command) {
    using namespace weather_ipc;
    if (command.action!=Action::startup && command.action!=Action::display) return SendResult::rejected;
    if (!pid) return SendResult::absent;
    if (command.monitor) return sendDisplay(pid,command.action==Action::startup?
        Display{Mode::normal,L"",L""}:command.value,command.monitor);
    if (command.action==Action::startup) return sendToProcess(pid,L"");
    return sendDisplay(pid,command.value);
}
}

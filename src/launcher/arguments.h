#pragma once
#include "../interface/transport.h"

namespace launcher_cli {
enum class Action { startup, selfTest, display, usage, invalid };
struct Command {
    Action action=Action::usage;
    taskbar_ipc::Display value{};
    taskbar_ipc::Target target{};
};
// count excludes argv[0]. Windows has already parsed quotes; an empty
// quoted argument still counts. Reserve leading -- for control options.
inline Command parse(int count,wchar_t const* const* args) {
    using namespace taskbar_ipc;
    if (count==0) return {Action::startup};
    uint32_t region=0;
    if (count>=3 && count<=4 && std::wstring_view(args[0])==L"--region") {
        for (auto c:std::wstring_view(args[1])) {
            if (c<L'0' || c>L'9' || region>6553) return {};
            region=region*10+unsigned(c-L'0');
        }
        if (!region || region>65535) return {};
        args+=2;count-=2;
    }
    if (count<0 || count>2) return {};
    const std::wstring_view first=args[0];
    if (first==L"--self-test" && count==1 && !region) return {Action::selfTest};
    if (first.starts_with(L"--")) return {};
    Display value{count==1?Mode::mosaic:Mode::normal,std::wstring(first),
                  count==2?std::wstring(args[1]):std::wstring{}};
    if (value.empty()) return region?Command{}:Command{Action::startup};
    auto target=foregroundTarget();
    target.region=region;
    return {validDisplay(value)?Action::display:Action::invalid,std::move(value),target};
}
// Startup and explicit empty arguments send the same clear message. Do not
// merely probe the endpoint: a previous display must also be removed.
inline taskbar_ipc::SendResult send(DWORD pid,Command const& command) {
    using namespace taskbar_ipc;
    if (command.action!=Action::startup && command.action!=Action::display) return SendResult::rejected;
    if (!pid) return SendResult::absent;
    if (command.action==Action::startup) return sendToProcess(pid,L"");
    return sendRouted(pid,command.value,command.target);
}
}

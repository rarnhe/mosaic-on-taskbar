#pragma once
#include "../interface/transport.h"

namespace launcher_cli {
enum class Action { startup, stop, selfTest, display, usage, invalid };
struct Command {
    Action action=Action::usage;
    std::vector<taskbar_ipc::Display> slots;
};
// Preserve empty arguments. Only the first middle dot separates the two lines.
inline Command parse(int count,wchar_t const* const* args) {
    using namespace taskbar_ipc;
    if (count==0) return {Action::startup};
    if (count<0) return {};
    if (count==1 && std::wstring_view(args[0])==L"--self-test") return {Action::selfTest};
    if (count==1 && std::wstring_view(args[0])==L"--exit") return {Action::stop};
    Command command{Action::display};
    if (size_t(count)>maxSlots || std::wstring_view(args[0]).starts_with(L"--")) return {};
    bool any=false;
    for (int i=0;i<count;++i) {
        std::wstring_view text=args[i];
        auto& item=command.slots.emplace_back();
        if (text.empty()) continue;
        auto split=text.find(L'\u00b7');
        item.mode=split==text.npos?Mode::mosaic:Mode::normal;
        item.title=text.substr(0,split);
        if (split!=text.npos) item.message=text.substr(split+1);
        if (!validDisplay(item)) return {Action::invalid};
        if (item.empty()) item={};
        else any=true;
    }
    return any?std::move(command):Command{Action::startup};
}
inline taskbar_ipc::SendResult send(DWORD pid,Command const& command) {
    using namespace taskbar_ipc;
    if (command.action!=Action::startup && command.action!=Action::display) return SendResult::rejected;
    if (!pid) return SendResult::absent;
    if (command.action==Action::startup) return sendSlots(pid,{Display{}});
    return sendSlots(pid,command.slots);
}
}

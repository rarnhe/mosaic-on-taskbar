#include "../src/bridge/runtime.h"
#include "../src/launcher/arguments.h"
#include <initializer_list>
#include <atomic>
#include <iostream>

using winrt::Windows::Foundation::IAsyncAction;
IAsyncAction countClose(std::atomic_uint& calls,bool failFirst) {
    if (++calls==1 && failFirst) throw winrt::hresult_error(E_FAIL);
    co_return;
}
bool awaitRetirement(DWORD pid) {
    for (unsigned i=0;i<200;++i) {
        if (!taskbar_ipc::findEndpoint(pid)) return true;
        Sleep(10);
    }
    return false;
}
int testLifecycle() {
    using namespace taskbar_ipc;
    const auto pid=GetCurrentProcessId();
    std::atomic_uint uiCalls{},unused{};
    auto owner=std::make_shared<int>(0);
    if (findEndpoint(pid)) return 1;
    auto first=bridge::Runtime::subscribe(1);
    auto second=bridge::Runtime::subscribe(2);
    if (first!=second || !first->trackUi(10,owner,[&] { return countClose(uiCalls,true); }) ||
        !first->trackUi(10,owner,[&] { return countClose(unused,false); })) return 2;
    auto expired=std::make_shared<int>(0);
    first->trackUi(20,expired,[&] { return countClose(unused,false); });
    expired.reset();
    first->forget(1,true);
    if (first->stopping() || sendSlots(pid,{{Mode::normal,L"still active",L""}})!=SendResult::accepted) return 3;
    // The retired public removal message must not close the resident receiver.
    DWORD_PTR ack{};
    if (!SendMessageTimeoutW(findEndpoint(pid),WM_APP+49,0,0,SMTO_ABORTIFHUNG,1000,&ack) ||
        first->stopping() || sendSlots(pid,{{Mode::normal,L"still active",L""}})!=SendResult::accepted) return 4;
    second->forget(2,true);
    if (!first->stopping() || first->trackUi(11,owner,[&]{return countClose(unused,false);}) ||
        !awaitRetirement(pid) || uiCalls!=2 || unused!=0) return 5;
    auto next=bridge::Runtime::subscribe(3);
    if (first==next || next->stopping() || next->display()!=Display{}) return 6;
    next->forget(3,true);
    return awaitRetirement(pid)?0:7;
}
int testProtocol() {
    using namespace taskbar_ipc;
    const Display normal{Mode::normal,L"😄",L"状态"},mosaic{Mode::mosaic,L"点阵",L""};
    for (auto const& value:{Display{},normal,mosaic,Display{Mode::normal,L"",L""},
                            Display{Mode::normal,std::wstring(maxUnits,L'x'),std::wstring(maxUnits,L'y')}}) {
        auto bytes=encodePacket(value);
        if (bytes.size()<headerBytes || decodePacket(bytes)!=value ||
            get16(bytes,0)!=packetVersion || get32(bytes,4)!=bytes.size()-headerBytes) return 60;
        for (size_t n=0;n<bytes.size();++n)
            if (decodePacket(std::span<const uint8_t>(bytes.data(),n))) return 61;
        auto extra=bytes;extra.push_back(0);
        if (decodePacket(extra)) return 62;
    }
    auto bytes=encodePacket(normal);
    auto wrongVersion=bytes;wrongVersion[0]=2;
    auto unknown=bytes;unknown[2]=255;
    auto tooMany=bytes;tooMany[8]=255;tooMany[9]=255;
    auto invalidUtf=encodePacket(Display{Mode::normal,L"x",L""});
    invalidUtf[10]=0;invalidUtf[11]=0xd8; // unpaired high surrogate
    if (decodePacket(wrongVersion)||decodePacket(unknown)||
        decodePacket(tooMany)||decodePacket(invalidUtf)||
        !encodePacket(Display{Mode::mosaic,L"x",L"y"}).empty()) return 63;
    TextState state;
    std::vector<Display> items{normal,{},mosaic};
    auto batch=encodeSlots(items);
    COPYDATASTRUCT route{slotsMessage,static_cast<DWORD>(batch.size()),batch.data()};
    if (!state.receive(&route) || state.frame()->slots!=items ||
        !state.frame()->at(2).empty() || !state.frame()->at(4).empty()) return 81;
    const auto epoch=state.frame()->epoch;
    for (DWORD n=0;n<batch.size();++n) {
        route.cbData=n;
        if (state.receive(&route) || state.frame()->slots!=items || state.frame()->epoch!=epoch) return 82;
    }
    batch.push_back(0);
    if (decodeSlots(batch)) return 84;
    batch[0]=255;
    if (decodeSlots(batch)) return 85;
    return 0;
}
int testText() {
    using namespace taskbar_ipc;
    const auto pid=GetCurrentProcessId();
    if (sendSlots(pid,{{Mode::normal,L"test",L""}})!=SendResult::absent) return 10;
    auto runtime=bridge::Runtime::subscribe(1);
    if (!runtime->displayText().empty() || runtime->display()!=Display{}) return 11;
    // Real cross-process WM_COPYDATA: the child sends to the parent's receiver.
    wchar_t exe[32768]{};
    const DWORD len=GetModuleFileNameW(nullptr,exe,32768);
    if (!len || len>=32768) return 18;
    std::wstring command=L"\""+std::wstring(exe,len)+L"\" text-child "+std::to_wstring(pid);
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&child)) return 19;
    CloseHandle(child.hThread);
    const auto wait=WaitForSingleObject(child.hProcess,5000);
    DWORD result=1;
    if (wait==WAIT_OBJECT_0) GetExitCodeProcess(child.hProcess,&result);
    CloseHandle(child.hProcess);
    if (wait!=WAIT_OBJECT_0 || result!=0 || runtime->displayText()!=L"温度 25°C" || runtime->display().mode!=Mode::normal) return 12;
    if (sendSlots(pid,{{Mode::normal,std::wstring(maxUnits+1,L'x'),L""}})!=SendResult::rejected ||
        sendSlots(pid,{{Mode::normal,L"line\nbreak",L""}})!=SendResult::rejected) return 13;
    HWND endpoint=FindWindowExW(HWND_MESSAGE,nullptr,windowClass,nullptr);
    DWORD endpointPid{};
    while (endpoint) {
        GetWindowThreadProcessId(endpoint,&endpointPid);
        if (endpointPid==pid) break;
        endpoint=FindWindowExW(HWND_MESSAGE,endpoint,windowClass,nullptr);
    }
    if (!endpoint) return 14;
    wchar_t malformed[]={L'x',L'y'};
    COPYDATASTRUCT bad{slotsMessage,sizeof(malformed),malformed};
    DWORD_PTR ack{};
    if (!SendMessageTimeoutW(endpoint,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&bad),SMTO_ABORTIFHUNG,2000,&ack) ||
        ack!=0 || runtime->displayText()!=L"温度 25°C") return 15;
    Display normal{Mode::normal,L"标题",L"消息"};
    Display mosaic{Mode::mosaic,L"点阵",L""};
    if (sendSlots(pid,{normal})!=SendResult::accepted || runtime->display()!=normal ||
        sendSlots(pid,{mosaic})!=SendResult::accepted || runtime->display()!=mosaic) return 20;
    if (sendSlots(pid,{{Mode::mosaic,L"x",L"invalid"}})!=SendResult::rejected ||
        sendSlots(pid,{{static_cast<Mode>(3),L"x",L""}})!=SendResult::rejected ||
        runtime->display()!=mosaic) return 21;
    const wchar_t* emojiArgs[]={L"😄",L""};
    for (int count:{2,1,2}) {
        auto command=launcher_cli::parse(count,emojiArgs);
        if (launcher_cli::send(pid,command)!=SendResult::accepted ||
            runtime->display()!=Display{Mode::mosaic,L"😄",L""} || runtime->frame()->slots.size()!=size_t(count)) return 59;
    }
    const wchar_t* args[]={L"今日·天气",L"",L"晴朗"};
    auto batch=launcher_cli::parse(3,args);
    if (launcher_cli::send(pid,batch)!=SendResult::accepted || runtime->frame()->slots!=batch.slots) return 86;
    Display upper{Mode::normal,L"标题",L""}, lower{Mode::normal,L"",L"消息"};
    if (sendSlots(pid,{upper})!=SendResult::accepted || runtime->display()!=upper ||
        sendSlots(pid,{lower})!=SendResult::accepted || runtime->display()!=lower) return 22;
    if (sendSlots(pid,{Display{}})!=SendResult::accepted || runtime->display()!=Display{} || !runtime->display().empty()) return 16;
    // Real receiver: no-argument and empty-argument CLI paths both clear
    // existing text without stopping the endpoint or reattaching.
    const wchar_t* emptyArg[]={L""};
    const wchar_t* emptyPair[]={L"",L""};
    for (auto command:{launcher_cli::parse(0,nullptr),launcher_cli::parse(1,emptyArg),launcher_cli::parse(2,emptyPair)}) {
        if (sendSlots(pid,{mosaic})!=SendResult::accepted ||
            launcher_cli::send(pid,command)!=SendResult::accepted ||
            runtime->display()!=Display{} || !findEndpoint(pid) || runtime->stopping()) return 24;
    }
    for (auto blank:{Display{Mode::mosaic,L"",L""},Display{Mode::normal,L"",L""}}) {
        if (sendSlots(pid,{blank})!=SendResult::accepted || !runtime->display().empty()) return 25;
    }
    if (sendSlots(pid,{upper})!=SendResult::accepted || runtime->display()!=upper) return 26;
    const auto snapshot=runtime->frame();
    auto broken=encodeSlots({upper});
    broken[10]=255;
    COPYDATASTRUCT unsupported{slotsMessage,static_cast<DWORD>(broken.size()),broken.data()};
    if (sendPayload(pid,unsupported)!=SendResult::rejected || runtime->frame()->at(1)!=upper ||
        runtime->frame()->epoch!=snapshot->epoch) return 76;
    if (snapshot->at(1)!=upper || snapshot->epoch==std::chrono::steady_clock::time_point{} ||
        sendSlots(pid,{upper})!=SendResult::accepted || runtime->frame()->request!=snapshot->request+1) return 56;
    wchar_t obsolete[]={2,2,L'x',0,0};
    COPYDATASTRUCT scoped{0x57535433,sizeof(obsolete),obsolete};
    if (sendPayload(pid,scoped)!=SendResult::rejected || runtime->display()!=upper) return 55;
    runtime->forget(1,true);
    if (!awaitRetirement(pid) || sendSlots(pid,{{Mode::normal,L"late",L""}})!=SendResult::absent) return 17;
    return 0;
}
int testArguments() {
    using namespace launcher_cli;
    using namespace taskbar_ipc;
    auto parseList=[](std::initializer_list<wchar_t const*> args) {
        return parse(static_cast<int>(args.size()),args.begin());
    };
    if (parseList({}).action!=Action::startup || parseList({L"--self-test"}).action!=Action::selfTest) return 40;
    if (parseList({L"--monitor",L"2",L"text"}).action!=Action::usage ||
        parseList({L"--monitor",L"1"}).action!=Action::usage ||
        parseList({L"--monitor",L"0",L"text"}).action!=Action::usage) return 57;
    const Display today{Mode::mosaic,L"今日天气",L""},sun{Mode::mosaic,L"晴朗",L""};
    auto single=parseList({L"今日天气·晴朗"});
    auto pair=parseList({L"今日天气",L"晴朗"});
    auto mixed=parseList({L"今日·天气",L"",L"晴朗",L"😄"});
    if (single.action!=Action::display ||
        single.slots!=std::vector<Display>{{Mode::normal,L"今日天气",L"晴朗"}} ||
        pair.slots!=std::vector<Display>{today,sun} ||
        mixed.slots!=std::vector<Display>{{Mode::normal,L"今日",L"天气"},{},sun,{Mode::mosaic,L"😄",L""}}) return 41;
    if (parseList({L"",L"晴朗"}).slots!=std::vector<Display>{{},sun} ||
        parseList({L"·下·行",L"标题·"}).slots!=std::vector<Display>{{Mode::normal,L"",L"下·行"},{Mode::normal,L"标题",L""}} ||
        parseList({L""}).action!=Action::startup || parseList({L"",L""}).action!=Action::startup) return 42;
    for (auto option:{L"--text",L"--normal",L"--mosaic",L"--unknown-option",L"--self-test",L"--region"})
        if (parseList({option,L"x"}).action!=Action::usage) return 43;
    if (parseList({L"--region",L"3",L"hello"}).action!=Action::usage ||
        parseList({L"line\nbreak"}).action!=Action::invalid) return 44;
    std::wstring longText(maxUnits+1,L'x');
    if (parseList({longText.c_str()}).action!=Action::invalid ||
        parseList({L"ok",longText.c_str()}).action!=Action::invalid) return 45;
    return 0;
}
int testStartup() {
    using namespace taskbar_ipc;
    unsigned starts=0,sends=0;
    auto start=[&] { ++starts; return true; };
    if (deliverWithStartup([&]{++sends;return SendResult::accepted;},start)!=SendResult::accepted ||
        starts || sends!=1) return 30;
    if (deliverWithStartup([]{return SendResult::rejected;},start)!=SendResult::rejected || starts) return 31;
    if (deliverWithStartup([]{return SendResult::absent;},[&]{++starts;return false;})!=SendResult::startupFailed ||
        starts!=1) return 32;
    if (deliverWithStartup([]{return SendResult::absent;},start,30,5)!=SendResult::absent || starts!=2) return 33;
    const auto pid=GetCurrentProcessId();
    std::shared_ptr<bridge::Runtime> runtime;
    std::thread delayed;
    Display normal{Mode::normal,L"标题",L"消息"};
    Display mosaic{Mode::mosaic,L"你好 Windows",L""};
    const auto result=deliverWithStartup([&]{return sendSlots(pid,{normal});},[&]{
        ++starts;
        delayed=std::thread([&]{
            Sleep(100);
            runtime=bridge::Runtime::subscribe(1);
        });
        return true;
    },3000,20);
    if (delayed.joinable()) delayed.join();
    if (result!=SendResult::accepted || starts!=3 || !runtime || runtime->display()!=normal) return 34;
    if (deliverWithStartup([&]{return sendSlots(pid,{mosaic});},start)!=SendResult::accepted ||
        starts!=3 || runtime->display()!=mosaic) return 35;
    if (deliverWithStartup([&]{return launcher_cli::send(pid,launcher_cli::parse(0,nullptr));},start)!=SendResult::accepted ||
        starts!=3 || runtime->display()!=Display{}) return 37;
    runtime->forget(1,true);
    if (!awaitRetirement(pid)) return 36;
    if (launcher_cli::send(pid,launcher_cli::parse(0,nullptr))!=SendResult::absent) return 38;
    return 0;
}
int main(int argc,char** argv) {
    if (argc==3 && std::string_view(argv[1])=="text-child") {
        const auto pid=static_cast<DWORD>(std::stoul(argv[2]));
        return taskbar_ipc::sendSlots(pid,{{taskbar_ipc::Mode::normal,L"温度 25°C",L""}})==taskbar_ipc::SendResult::accepted ? 0 : 1;
    }
    if (argc==2 && std::string_view(argv[1])=="arguments") return testArguments();
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    try {
        if (argc==2 && std::string_view(argv[1])=="text") return testText();
        if (argc==2 && std::string_view(argv[1])=="startup") return testStartup();
        if (argc==2 && std::string_view(argv[1])=="lifecycle") return testLifecycle();
        if (argc==2 && std::string_view(argv[1])=="protocol") return testProtocol();
        return 1;
    } catch (winrt::hresult_error const& e) {
        std::wcerr<<L"Interface HRESULT "<<std::hex<<e.code().value<<L" "<<e.message().c_str()<<L"\n";
        return 7;
    }
}

#include "../src/unload/cleanup_runtime.h"
#include "../src/launcher/arguments.h"
#include <initializer_list>
#include <atomic>
#include <iostream>

using winrt::Windows::Foundation::IAsyncAction;
IAsyncAction countClose(std::atomic_uint& calls,bool failFirst) {
    if (++calls==1 && failFirst) throw winrt::hresult_error(E_FAIL);
    co_return;
}
int exercise(DWORD pid) {
    std::atomic_uint siteCalls{},uiCalls{},secondSite{},unused{};
    auto dispatcherOwner=std::make_shared<int>(0);
    if (cleanup::request(pid)!=cleanup::Result::absent) return 1;
    auto first=cleanup::Runtime::subscribe(1,[&] { return countClose(siteCalls,true); });
    auto second=cleanup::Runtime::subscribe(2,[&] { return countClose(secondSite,false); });
    if (first!=second || !first->trackUi(10,dispatcherOwner,[&] { return countClose(uiCalls,false); }) ||
        !first->trackUi(10,dispatcherOwner,[&] { return countClose(unused,false); })) return 2;
    auto endedDispatcher=std::make_shared<int>(0);
    first->trackUi(20,endedDispatcher,[&] { return countClose(unused,true); });
    endedDispatcher.reset();
    if (cleanup::request(pid)!=cleanup::Result::failed || !first->stopping() ||
        first->trackUi(11,dispatcherOwner,[&] { return countClose(unused,false); })) return 3;
    if (cleanup::request(pid)!=cleanup::Result::removed ||
        siteCalls!=2 || uiCalls!=1 || secondSite!=1 || unused!=0) return 4;
    auto next=cleanup::Runtime::subscribe(3,[&] { return countClose(unused,false); });
    if (first==next || next->stopping() || cleanup::request(pid)!=cleanup::Result::removed ||
        unused!=1) return 5;
    if (cleanup::request(pid)!=cleanup::Result::absent || unused!=1) return 6;
    return 0;
}
int testText() {
    using namespace weather_ipc;
    const auto pid=GetCurrentProcessId();
    if (sendToProcess(pid,L"test")!=SendResult::absent) return 10;
    std::atomic_uint calls{};
    auto runtime=cleanup::Runtime::subscribe(1,[&] { return countClose(calls,false); });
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
    if (wait!=WAIT_OBJECT_0 || result!=0 || runtime->displayText()!=L"温度 25°C" || runtime->display().mode!=Mode::nativeText) return 12;
    if (sendToProcess(pid,std::wstring(maxUnits+1,L'x'))!=SendResult::rejected ||
        sendToProcess(pid,L"line\nbreak")!=SendResult::rejected) return 13;
    HWND endpoint=FindWindowExW(HWND_MESSAGE,nullptr,windowClass,nullptr);
    DWORD endpointPid{};
    while (endpoint) {
        GetWindowThreadProcessId(endpoint,&endpointPid);
        if (endpointPid==pid) break;
        endpoint=FindWindowExW(HWND_MESSAGE,endpoint,windowClass,nullptr);
    }
    if (!endpoint) return 14;
    wchar_t malformed[]={L'x',L'y'};
    COPYDATASTRUCT bad{textMessage,sizeof(malformed),malformed};
    DWORD_PTR ack{};
    if (!SendMessageTimeoutW(endpoint,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&bad),SMTO_ABORTIFHUNG,2000,&ack) ||
        ack!=0 || runtime->displayText()!=L"温度 25°C") return 15;
    Display normal{Mode::normal,L"标题",L"消息"};
    Display mosaic{Mode::mosaic,L"点阵",L""};
    if (sendDisplay(pid,normal)!=SendResult::accepted || runtime->display()!=normal ||
        sendDisplay(pid,mosaic)!=SendResult::accepted || runtime->display()!=mosaic) return 20;
    if (sendDisplay(pid,{Mode::mosaic,L"x",L"invalid"})!=SendResult::rejected ||
        sendDisplay(pid,{static_cast<Mode>(3),L"x",L""})!=SendResult::rejected ||
        runtime->display()!=mosaic) return 21;
    const wchar_t* emojiArgs[]={L"😄",L""};
    for (int count:{2,1,2}) {
        auto command=launcher_cli::parse(count,emojiArgs);
        if (launcher_cli::send(pid,command)!=SendResult::accepted ||
            runtime->display()!=Display{count==2?Mode::normal:Mode::mosaic,L"😄",L""}) return 59;
    }
    Display upper{Mode::normal,L"标题",L""}, lower{Mode::normal,L"",L"消息"};
    if (sendDisplay(pid,upper)!=SendResult::accepted || runtime->display()!=upper ||
        sendDisplay(pid,lower)!=SendResult::accepted || runtime->display()!=lower ||
        sendDisplay(pid,Display{})!=SendResult::rejected) return 22;
    wchar_t nativeWire[]={0,L'x',0,0};
    COPYDATASTRUCT invalidMode{displayMessage,sizeof(nativeWire),nativeWire};
    if (!SendMessageTimeoutW(endpoint,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&invalidMode),SMTO_ABORTIFHUNG,2000,&ack) ||
        ack!=0 || runtime->display()!=lower) return 23;
    if (sendToProcess(pid,L"")!=SendResult::accepted || runtime->display()!=Display{} || !runtime->display().empty()) return 16;
    // Real receiver: no-argument and empty-argument CLI paths both clear
    // existing text without stopping the endpoint or reattaching.
    const wchar_t* emptyArg[]={L""};
    const wchar_t* emptyPair[]={L"",L""};
    for (auto command:{launcher_cli::parse(0,nullptr),launcher_cli::parse(1,emptyArg),launcher_cli::parse(2,emptyPair)}) {
        if (sendDisplay(pid,mosaic)!=SendResult::accepted ||
            launcher_cli::send(pid,command)!=SendResult::accepted ||
            runtime->display()!=Display{} || !findEndpoint(pid) || runtime->stopping()) return 24;
    }
    for (auto blank:{Display{Mode::mosaic,L"",L""},Display{Mode::normal,L"",L""}}) {
        if (sendDisplay(pid,blank)!=SendResult::accepted || !runtime->display().empty()) return 25;
    }
    if (sendDisplay(pid,upper)!=SendResult::accepted || runtime->display()!=upper) return 26;
    const auto snapshot=runtime->frame();
    if (snapshot.content!=upper || snapshot.epoch==std::chrono::steady_clock::time_point{} ||
        sendDisplay(pid,upper)!=SendResult::accepted || runtime->frame().epoch!=snapshot.epoch) return 56;
    wchar_t obsolete[]={2,2,L'x',0,0};
    COPYDATASTRUCT scoped{0x57535433,sizeof(obsolete),obsolete};
    if (sendPayload(pid,scoped)!=SendResult::rejected || runtime->display()!=upper) return 55;
    if (cleanup::request(pid)!=cleanup::Result::removed || calls!=1 ||
        sendToProcess(pid,L"late")!=SendResult::absent) return 17;
    return 0;
}
int testArguments() {
    using namespace launcher_cli;
    using namespace weather_ipc;
    auto parseList=[](std::initializer_list<wchar_t const*> args) {
        return parse(static_cast<int>(args.size()),args.begin());
    };
    if (parseList({}).action!=Action::startup || parseList({L"--self-test"}).action!=Action::selfTest) return 40;
    if (parseList({L"--monitor",L"2",L"text"}).action!=Action::usage ||
        parseList({L"--monitor",L"1"}).action!=Action::usage ||
        parseList({L"--monitor",L"0",L"text"}).action!=Action::usage) return 57;
    auto one=parseList({L"你好 Windows"}),two=parseList({L"CPU 25% Memory 8.2GB",L"正常"});
    if (one.action!=Action::display || one.value!=Display{Mode::mosaic,L"你好 Windows",L""} ||
        two.action!=Action::display || two.value!=Display{Mode::normal,L"CPU 25% Memory 8.2GB",L"正常"}) return 41;
    auto upper=parseList({L"CPU",L""}),lower=parseList({L"",L"正常"}),blank=parseList({L""}),both=parseList({L"",L""});
    if (upper.action!=Action::display || upper.value!=Display{Mode::normal,L"CPU",L""} ||
        lower.action!=Action::display || lower.value!=Display{Mode::normal,L"",L"正常"} ||
        blank.action!=Action::startup || blank.value!=Display{} ||
        both.action!=Action::startup || both.value!=Display{} ||
        parseList({}).value!=Display{} || !Display{}.empty()) return 42;
    const auto emojiDots=parseList({L"😄"});
    const auto emojiText=parseList({L"😄",L""});
    if (emojiDots.action!=Action::display || emojiDots.value!=Display{Mode::mosaic,L"😄",L""} ||
        emojiText.action!=Action::display || emojiText.value!=Display{Mode::normal,L"😄",L""}) return 58;
    for (auto option:{L"--text",L"--normal",L"--mosaic",L"--unknown-option",L"--self-test"})
        if (parseList({option,L"x"}).action!=Action::usage) return 43;
    if (parseList({L"a",L"b",L"c"}).action!=Action::usage ||
        parseList({L"line\nbreak"}).action!=Action::invalid) return 44;
    std::wstring longText(maxUnits+1,L'x');
    if (parseList({longText.c_str()}).action!=Action::invalid ||
        parseList({L"ok",longText.c_str()}).action!=Action::invalid) return 45;
    return 0;
}
int testStartup() {
    using namespace weather_ipc;
    unsigned starts=0,sends=0;
    auto start=[&] { ++starts; return true; };
    if (deliverWithStartup([&]{++sends;return SendResult::accepted;},start)!=SendResult::accepted ||
        starts || sends!=1) return 30;
    if (deliverWithStartup([]{return SendResult::rejected;},start)!=SendResult::rejected || starts) return 31;
    if (deliverWithStartup([]{return SendResult::absent;},[&]{++starts;return false;})!=SendResult::startupFailed ||
        starts!=1) return 32;
    if (deliverWithStartup([]{return SendResult::absent;},start,30,5)!=SendResult::absent || starts!=2) return 33;
    const auto pid=GetCurrentProcessId();
    std::atomic_uint calls{};
    std::shared_ptr<cleanup::Runtime> runtime;
    std::thread delayed;
    Display normal{Mode::normal,L"标题",L"消息"};
    Display mosaic{Mode::mosaic,L"你好 Windows",L""};
    const auto result=deliverWithStartup([&]{return sendDisplay(pid,normal);},[&]{
        ++starts;
        delayed=std::thread([&]{
            Sleep(100);
            runtime=cleanup::Runtime::subscribe(1,[&]{return countClose(calls,false);});
        });
        return true;
    },3000,20);
    if (delayed.joinable()) delayed.join();
    if (result!=SendResult::accepted || starts!=3 || !runtime || runtime->display()!=normal) return 34;
    if (deliverWithStartup([&]{return sendDisplay(pid,mosaic);},start)!=SendResult::accepted ||
        starts!=3 || runtime->display()!=mosaic) return 35;
    if (deliverWithStartup([&]{return launcher_cli::send(pid,launcher_cli::parse(0,nullptr));},start)!=SendResult::accepted ||
        starts!=3 || runtime->display()!=Display{}) return 37;
    if (cleanup::request(pid)!=cleanup::Result::removed || calls!=1 || findEndpoint(pid)) return 36;
    if (launcher_cli::send(pid,launcher_cli::parse(0,nullptr))!=SendResult::absent) return 38;
    return 0;
}
int main(int argc,char** argv) {
    if (argc==3 && std::string_view(argv[1])=="text-child") {
        const auto pid=static_cast<DWORD>(std::stoul(argv[2]));
        return weather_ipc::sendToProcess(pid,L"温度 25°C")==weather_ipc::SendResult::accepted ? 0 : 1;
    }
    if (argc==2 && std::string_view(argv[1])=="arguments") return testArguments();
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    try {
        if (argc==2 && std::string_view(argv[1])=="text") return testText();
        if (argc==2 && std::string_view(argv[1])=="startup") return testStartup();
        for (int i=0;i<32;++i) {
            const auto result=exercise(GetCurrentProcessId());
            if (result) {
                std::cerr<<"Cleanup cycle "<<i<<", assertion "<<result<<" failed\n";
                return result;
            }
        }
    } catch (winrt::hresult_error const& e) {
        std::wcerr<<L"Cleanup HRESULT "<<std::hex<<e.code().value<<L" "<<e.message().c_str()<<L"\n";
        return 7;
    }
}

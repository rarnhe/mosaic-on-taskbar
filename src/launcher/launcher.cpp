#include "../diagnostics/diagnostics.h"
#include "../ui/shared/identity.h"
#include "arguments.h"
#include <filesystem>
#include <iostream>
#include <winrt/base.h>
#include <xamlom.h>
namespace {
int startWeather() {
    try{
        winrt::init_apartment();
        DWORD pid=0;
        auto tray=FindWindowW(L"Shell_TrayWnd",nullptr);
        if(!tray || !GetWindowThreadProcessId(tray,&pid))return 2;
        wchar_t exe[32768]{};
        if(!GetModuleFileNameW(nullptr,exe,32768))return 3;
        auto dir=std::filesystem::path(exe).parent_path();
        auto dll=dir/L"WeatherXaml.dll";
        if(!diagnostics::append(dir,L"WeatherXaml.log",L"Launcher: Explorer PID="+std::to_wstring(pid)))std::wcerr<<L"Cannot write diagnostic log\n";
        std::wcout<<L"Log: "<<(dir/L"WeatherXaml.log").wstring()<<L"\nTree: "<<(dir/L"XamlTree.txt").wstring()<<L"\n";
        if(!std::filesystem::exists(dll)){std::wcerr<<L"Missing WeatherXaml.dll\n";return 4;}
        auto module=LoadLibraryExW(L"Windows.UI.Xaml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module)return 5;
        using Init=HRESULT(WINAPI*)(LPCWSTR,DWORD,LPCWSTR,LPCWSTR,CLSID,LPCWSTR);
        auto init=reinterpret_cast<Init>(GetProcAddress(module,"InitializeXamlDiagnosticsEx"));
        if(!init)return 6;
        wchar_t system[32768]{};
        if(!GetSystemDirectoryW(system,32768))return 7;
        auto xaml=std::filesystem::path(system)/L"Windows.UI.Xaml.dll";
        HRESULT hr=E_FAIL;
        unsigned connected=0;
        for(int i=1;i<=20;++i){
            auto endpoint=L"VisualDiagConnection"+std::to_wstring(i);
            hr=init(endpoint.c_str(),pid,xaml.c_str(),dll.c_str(),TapId,L"");
            diagnostics::append(dir,L"WeatherXaml.log",endpoint+L" HRESULT="+diagnostics::hr(hr));
            if(SUCCEEDED(hr))++connected;
            // Other names may refer to separate XAML diagnostic endpoints.
            // Keep the search bounded; log every result, not just the first success.
        }
        std::wcout<<L"Last endpoint HRESULT: 0x"<<std::hex<<static_cast<unsigned>(hr)<<L"\n";
        std::wcout<<L"Successful endpoints: "<<std::dec<<connected<<L"/20 (not proof of target discovery)\n";
        return connected?0:8;
    }catch(winrt::hresult_error const& e){diagnostics::append(diagnostics::directory(),L"WeatherXaml.log",L"Launcher exception HRESULT="+diagnostics::hr(e.code())+L" "+e.message().c_str());return 9;}catch(...){diagnostics::append(diagnostics::directory(),L"WeatherXaml.log",L"Launcher unknown exception");return 9;}
}
void reportEndpoint(weather_ipc::SendResult result,int startupCode) {
    using weather_ipc::SendResult;
    const auto dir=diagnostics::directory();
    const auto pid=weather_ipc::taskbarPid();
    const auto status=result==SendResult::accepted ? L"accepted" :
        result==SendResult::absent ? L"absent after wait" :
        result==SendResult::startupFailed ? L"startup failed" : L"rejected or timed out";
    diagnostics::append(dir,L"WeatherXaml.log",std::wstring(L"Launcher endpoint: ")+status+
        L" Explorer PID="+std::to_wstring(pid)+L" startup exit="+std::to_wstring(startupCode));
}
int finish(weather_ipc::SendResult result,int startupCode,bool text) {
    using weather_ipc::SendResult;
    reportEndpoint(result,startupCode);
    switch (result) {
    case SendResult::accepted:
        std::wcout<<(text?L"Text accepted (visibility depends on layout).\n":L"Weather_Start endpoint ready.\n");
        return 0;
    case SendResult::absent:
        std::wcerr<<L"XAML attach returned success, but no Weather_Start endpoint appeared within 5 seconds.\n"
            <<L"Check WeatherXaml.log for CreateInstance, SetSite and receiver readiness.\n";
        return 3;
    case SendResult::startupFailed:
        std::wcerr<<L"Weather_Start startup failed (exit "<<startupCode<<L"). Check WeatherXaml.log and the matching WeatherXaml.dll.\n";
        return 5;
    default:
        std::wcerr<<L"Text rejected or receiver timed out. If Explorer still has an older WeatherXaml.dll loaded, "
            <<L"restart Explorer explicitly with WeatherXamlUnload.exe --restart-explorer, then retry.\n";
        return 4;
    }
}
}
int wmain(int argc,wchar_t** argv){
    const auto command=launcher_cli::parse(argc-1,argv+1);
    using launcher_cli::Action;
    if(command.action==Action::selfTest){
        auto h=LoadLibraryExW(L"Windows.UI.Xaml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!h)return 1;
        auto ok=GetProcAddress(h,"InitializeXamlDiagnosticsEx")!=nullptr;
        FreeLibrary(h);return ok?0:1;
    }
    using namespace weather_ipc;
    if (command.action==Action::usage) {
        std::wcerr << L"Usage: Weather_Start.exe [--monitor N] [\"mosaic text\" | \"Title\" \"Message\"]\nUse WeatherXamlUnload.exe to remove the greeting.\n";
        return 2;
    }
    if (command.action==Action::invalid) {
        std::wcerr<<L"Invalid text: at most 512 UTF-16 units per field, no control characters.\n";
        return 4;
    }
    const bool text=command.action==Action::display;
    int startupCode=0;
    auto start=[&] {
        std::wcout<<L"No active endpoint; starting Weather_Start...\n";
        startupCode=startWeather();
        return startupCode==0;
    };
    auto send=[&] {
        return launcher_cli::send(taskbarPid(),command);
    };
    const auto result=deliverWithStartup(send,start);
    return finish(result,startupCode,text);
}

#include "../resident/hosts.h"
#include <shellapi.h>

namespace {
int report(int code,const char* message) {
    // Retain redirected CLI errors without allocating or attaching a console.
    HANDLE err=GetStdHandle(STD_ERROR_HANDLE);
    DWORD written{};
    if (err && err!=INVALID_HANDLE_VALUE)
        WriteFile(err,message,static_cast<DWORD>(std::strlen(message)),&written,nullptr);
    return code;
}
int execute(launcher_cli::Command const& cmd) {
    using launcher_cli::Action;
    if (cmd.action==Action::usage)
        return report(2,"Usage: MosaicTaskbar [text ... | --exit | --self-test]\r\n");
    if (cmd.action==Action::invalid)
        return report(4,"Invalid text: at most 512 UTF-16 units per field, no control characters.\r\n");
    if (cmd.action==Action::selfTest) {
        taskbar_visual::Dispatcher queue;
        winrt::Windows::UI::Composition::Compositor compositor;
        auto root=compositor.CreateContainerVisual();
        taskbar::RenderLayout scene;
        scene.first=1;
        scene.pending={{0,0,160,48,1,false},{200,0,160,48,1,false}};
        using taskbar_ipc::Mode;
        if (!scene.draw(root,false,{{{Mode::normal,L"a",L"g"},{Mode::mosaic,L"z",L""}},{},1}) ||
            scene.visibleMask!=3) return 5;
#ifdef TASKBAR_DIAGNOS
        resident::logEvent(L"Taskbar Composition self-test passed");
#endif
        return 0;
    }
    return resident::singleInstance(cmd,[&]{
        return resident::serve(cmd,[](resident::Hosts& hosts,taskbar_ipc::Frame const& frame) {
            const bool light=taskbar::systemOption(
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"SystemUsesLightTheme",false);
            hosts.update(taskbar::nativeBars(),taskbar::centeredBar(),light,frame);
        });
    });
}
}

int WINAPI WinMain(HINSTANCE,HINSTANCE,LPSTR,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    try {
        int count=0;
        auto args=CommandLineToArgvW(GetCommandLineW(),&count);
        if (!args || count<1) return 2;
        struct Release {LPWSTR* p;~Release(){LocalFree(p);}} release{args};
        auto command=launcher_cli::parse(count-1,args+1);
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        struct Apartment {~Apartment(){winrt::uninit_apartment();}} apartment;
        return execute(command);
    } catch (...) {
#ifdef TASKBAR_DIAGNOS
        resident::logEvent(L"Taskbar startup HRESULT="+diagnostics::hr(winrt::to_hresult()));
#endif
        return 1;
    }
}

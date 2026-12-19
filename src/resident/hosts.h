#pragma once
#include "receiver.h"
#include "../composition/desktop.h"
#include "preparation.h"
#include "../composition/dispatcher.h"
#include "../watcher/automation.h"
#include "../watcher/events.h"
#ifdef TASKBAR_DIAGNOS
#include "../diagnostics/diagnostics.h"
#endif
#include <map>

namespace resident {
#ifdef TASKBAR_DIAGNOS
inline void logEvent(std::wstring const& text) {
    diagnostics::append(diagnostics::directory(),diagnostics::eventFile,text);
}
inline void logTree(taskbar::Bar const& b,HWND child) {
    std::wostringstream out;
    out<<L"Taskbar hwnd="<<b.window<<L" pid="<<b.process<<L" thread="<<b.thread
       <<L" child="<<child<<L" bridge="<<b.bridge<<L" start="<<b.startWindow;
    EnumChildWindows(taskbar::window(b),[](HWND h,LPARAM p)->BOOL {
        wchar_t cls[128]{};
        RECT r{};
        if (GetClassNameW(h,cls,128) && GetWindowRect(h,&r)) {
            try {
                *reinterpret_cast<std::wostringstream*>(p)<<L"\r\n  hwnd="<<h<<L" parent="<<GetParent(h)
                    <<L" class="<<cls<<L" rect=("<<r.left<<L","<<r.top<<L","<<r.right<<L","<<r.bottom<<L")";
            } catch (...) {return FALSE;}
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&out));
    diagnostics::append(diagnostics::directory(),diagnostics::treeFile,out.str());
}
#endif

class Hosts {
    watcher::Events events;
    watcher::Probe probe;
    Preparation preparation;
    winrt::Windows::UI::Composition::Compositor compositor;
    std::map<uintptr_t,std::unique_ptr<taskbar::DesktopSurface>> surfaces;
    uint64_t lastRequest=0;
#ifdef TASKBAR_DIAGNOS
    const ULONGLONG started=GetTickCount64();
    size_t lastCount=0,lastShown=0;
#endif
public:
    void update(std::vector<taskbar::Bar> const& bars,bool centered,bool light,
                taskbar_ipc::Frame const& frame) {
        if (std::none_of(frame.slots.begin(),frame.slots.end(),[](auto const& d){return !d.empty();})) {
            events.watch({});
            preparation.submit({});
            surfaces.clear();
            probe.request({},true);
#ifdef TASKBAR_DIAGNOS
            lastShown=lastCount=0;
            logEvent(L"Taskbar desktop cleared");
#endif
            return;
        }
        const bool layoutEvent=events.pending();
        events.watch(bars);
        std::erase_if(surfaces,[&](auto const& entry) {
            return std::none_of(bars.begin(),bars.end(),[&](auto const& b){
                return b.sameOwner(entry.second->bar) && entry.second->owns(taskbar::window(b));
            });
        });
        const bool changed=std::any_of(bars.begin(),bars.end(),[&](auto const& bar){
            auto it=surfaces.find(bar.window);
            return it==surfaces.end() || !bar.sameLayout(it->second->bar);
        });
        probe.request(bars,layoutEvent || changed || lastRequest!=frame.request);
        lastRequest=frame.request;
        Scenes batch;
        for (auto const& b:bars) {
            const auto scale=(std::max)(1.,GetDpiForWindow(taskbar::window(b))/96.);
            auto rows=mosaic::gridRows((std::min)(b.client.width,b.client.height));
            for (unsigned i=0;i<(centered?2u:1u);++i) {
                auto slot=taskbar::firstRegion(b.index,centered)+i;
                auto const& d=frame.at(slot);
                if (!d.empty()) batch.emplace(slot,taskbar_visual::Scene{d,rows,taskbar::frameSeed(frame,slot),
                    scale,b.client.height>b.client.width,light});
            }
        }
        auto prepared=preparation.submit(std::move(batch));
        needsTicks=!prepared || bars.empty();
        if (!prepared && surfaces.empty()) return;
        size_t shown=0;
        for (auto const& b:bars) try {
            if (!surfaces.contains(b.window)) {
                auto next=std::make_unique<taskbar::DesktopSurface>();
                next->attach(b,compositor);
#ifdef TASKBAR_DIAGNOS
                logTree(b,next->child);
#endif
                surfaces.emplace(b.window,std::move(next));
            }
            auto& surface=*surfaces.at(b.window);
            auto controls=taskbar::nativeControls(b);
            [[maybe_unused]] const bool refined=probe.refine(b,controls);
            // UIA wakes the pump on changes. An unavailable provider must not force fast polling.
            auto scale=GetDpiForWindow(taskbar::window(b))/96.;
            if (scale<=0) scale=1;
            auto sections=taskbar::nativeSections(b,scale,centered,controls);
            if (!prepared && !b.concealed) {
                // Keep the old frame only while its geometry and assignment remain safe.
                if (surface.bar.sameLayout(b) && surface.layout.pending==sections &&
                    surface.layout.first==taskbar::firstRegion(b.index,centered)) continue;
                sections.clear();
            }
            if (surface.paint(b,scale,centered,std::move(sections),frame,light,prepared.get())) ++shown;
            for (auto const& screen:surface.layout.screens) if (screen)
                for (auto track:{&screen->titleTrack(),&screen->messageTrack(),&screen->dotTrack()})
                    if (track->scrolling() && !track->compositorAnimating()) needsTicks=true;
#ifdef TASKBAR_DIAGNOS
            auto status=L"Taskbar desktop hwnd="+std::to_wstring(b.window)+
                L" layout="+(refined?L"uia":L"native")+
                L" firstRegion="+std::to_wstring(surface.layout.first)+
                L" visibleMask="+std::to_wstring(surface.layout.visibleMask)+
                L" request="+std::to_wstring(frame.request);
            if (surface.last!=status) {surface.last=status;logEvent(status);}
#endif
        } catch (...) {
            surfaces.erase(b.window);
#ifdef TASKBAR_DIAGNOS
            logEvent(L"Taskbar surface hwnd="+std::to_wstring(b.window)+L" HRESULT="+diagnostics::hr(winrt::to_hresult()));
#endif
        }
#ifdef TASKBAR_DIAGNOS
        if (lastShown!=shown || lastCount!=bars.size()) {
            lastShown=shown;lastCount=bars.size();
            logEvent(L"Taskbar desktop displayed="+std::to_wstring(shown)+L"/"+std::to_wstring(bars.size())+
                L" runtimeMs="+std::to_wstring(GetTickCount64()-started));
        }
#endif
    }
};

template<class Tick> int serve(launcher_cli::Command const& command,Tick tick) {
    taskbar_visual::Dispatcher queue;
    Hosts hosts;
    Receiver receiver;
    receiver.open(command);
#ifdef TASKBAR_DIAGNOS
    logEvent(L"Taskbar resident ready");
#endif
    return receiver.pump([&](auto const& frame){tick(hosts,frame);});
}
}

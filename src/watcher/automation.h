#pragma once
#include "../taskbar/native.h"
#include <winrt/base.h>
#include <uiautomationclient.h>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <future>

namespace watcher {
// This client is used only in the MTA. Cache a whole taskbar in one cross-
// process query; never fetch names, window titles or the displayed text.
inline bool obstacle(std::wstring_view id,CONTROLTYPEID type) {
    if (id==L"RootGrid" || id==L"TaskbarFrameRepeater" || id==L"TaskbarFrame") return false;
    for (auto known:{L"TaskListButton",L"TaskListLabeledButton",L"SearchBox",L"SearchButton",
         L"SearchBoxButton",L"TaskViewButton",L"WidgetsButton",L"AugmentedEntryPointButton",
         L"ExperienceToggleButton",L"TaskbarOverflowButton",L"CopilotButton",L"SystemTrayFrame",
         L"SystemTrayFrameGrid",L"ClockButton",L"ShowDesktopButton"})
        if (id==known) return true;
    return type==UIA_ButtonControlTypeId || type==UIA_EditControlTypeId ||
        type==UIA_ListItemControlTypeId || type==UIA_TabItemControlTypeId ||
        type==UIA_MenuItemControlTypeId || type==UIA_SplitButtonControlTypeId ||
        type==UIA_CheckBoxControlTypeId || type==UIA_HyperlinkControlTypeId;
}
class Automation {
    winrt::com_ptr<IUIAutomation> client;
    winrt::com_ptr<IUIAutomationCondition> condition;
    winrt::com_ptr<IUIAutomationCacheRequest> cache;
public:
    Automation() {
#ifdef __IUIAutomation2_INTERFACE_DEFINED__
        constexpr CLSID automation8{0xe22ad333,0xb25f,0x460c,{0x83,0xd0,0x05,0x81,0x10,0x73,0x95,0xc9}};
        CoCreateInstance(automation8,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IUIAutomation),client.put_void());
#endif
        if (!client) winrt::check_hresult(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,
            __uuidof(IUIAutomation),client.put_void()));
#ifdef __IUIAutomation2_INTERFACE_DEFINED__
        winrt::com_ptr<IUIAutomation2> timed;
        if (SUCCEEDED(client->QueryInterface(__uuidof(IUIAutomation2),timed.put_void()))) {
            timed->put_ConnectionTimeout(500);
            timed->put_TransactionTimeout(500);
        }
#endif
        winrt::check_hresult(client->CreateTrueCondition(condition.put()));
        winrt::check_hresult(client->CreateCacheRequest(cache.put()));
        for (auto id:{UIA_BoundingRectanglePropertyId,UIA_ControlTypePropertyId,
                      UIA_AutomationIdPropertyId,UIA_IsOffscreenPropertyId})
            winrt::check_hresult(cache->AddProperty(id));
        winrt::check_hresult(cache->put_AutomationElementMode(AutomationElementMode_None));
    }
    taskbar::Controls read(taskbar::Bar const& bar) {
        winrt::com_ptr<IUIAutomationElement> root;
        winrt::check_hresult(client->ElementFromHandle(reinterpret_cast<UIA_HWND>(bar.window),root.put()));
        winrt::com_ptr<IUIAutomationElementArray> all;
        winrt::check_hresult(root->FindAllBuildCache(TreeScope_Descendants,condition.get(),cache.get(),all.put()));
        taskbar::Controls result;
        if (!all) return result;
        int count=0;
        winrt::check_hresult(all->get_Length(&count));
        for (int i=0;i<count && i<1024;++i) {
            winrt::com_ptr<IUIAutomationElement> item;
            RECT bounds{};
            BOOL offscreen{};
            CONTROLTYPEID type{};
            if (FAILED(all->GetElement(i,item.put())) || !item ||
                FAILED(item->get_CachedBoundingRectangle(&bounds)) ||
                FAILED(item->get_CachedControlType(&type)) ||
                (SUCCEEDED(item->get_CachedIsOffscreen(&offscreen)) && offscreen)) continue;
            auto r=taskbar::pixels(bounds);
            if (!taskbar::centerInside(r,bar.client) || r==bar.client) continue;
            BSTR name{};
            item->get_CachedAutomationId(&name);
            std::wstring_view id(name?name:L"");
            const bool start=id==L"StartButton" || id==L"StartMenuButton";
            const bool known=obstacle(id,type);
            SysFreeString(name);
            if (start) result.start=r;
            else if (known) {
                result.occupied.push_back(r);
                result.hasButtons=true;
            }
        }
        return result;
    }
};

struct Sample {
    taskbar::Bar bar;
    taskbar::Controls controls;
    std::chrono::steady_clock::time_point taken;
};
struct ProbeState {
#ifdef TASKBAR_TEST_HOST
    HANDLE stallStarted=nullptr;
#endif
    using Clock=std::chrono::steady_clock;
    std::mutex lock;
    std::condition_variable ready;
    bool stopping=false;
    const DWORD guiThread=GetCurrentThreadId();
    std::vector<taskbar::Bar> pending;
    std::vector<Sample> samples;
    Clock::time_point next{};
    std::promise<void> finished;
    void run() noexcept {
        try {winrt::init_apartment(winrt::apartment_type::multi_threaded);}
        catch (...) {return;}
        try {
            std::unique_ptr<Automation> api;
            for (;;) {
                std::vector<taskbar::Bar> bars;
                {
                    std::unique_lock guard(lock);
                    ready.wait(guard,[&]{return stopping || !pending.empty();});
                    if (stopping) break;
                    bars.swap(pending);
                }
                for (auto const& bar:bars) {
                    {std::lock_guard guard(lock);if (stopping) break;}
                    if (bar.concealed || !taskbar::validOwner(bar)) continue;
                    try {
#ifdef TASKBAR_TEST_HOST
                        if (stallStarted) {SetEvent(stallStarted);Sleep(1200);break;}
#endif
                        if (!api) api=std::make_unique<Automation>();
                        auto time=Clock::now();
                        auto controls=api->read(bar);
                        std::lock_guard guard(lock);
                        if (stopping || Clock::now()-time>std::chrono::milliseconds(900)) continue;
                        const bool changed=std::none_of(samples.begin(),samples.end(),[&](auto const& s){
                            return s.bar.sameLayout(bar) && s.controls.start==controls.start &&
                                s.controls.occupied==controls.occupied && s.controls.hasButtons==controls.hasButtons;
                        });
                        std::erase_if(samples,[&](auto const& s){return s.bar.window==bar.window;});
                        samples.push_back({bar,std::move(controls),time});
                        if (changed) PostThreadMessageW(guiThread,WM_APP+72,0,0);
                    } catch (...) {api.reset();} // retry when Explorer has recovered
                }
            }
        } catch (...) {}
        winrt::uninit_apartment();
    }
public:
    void request(std::vector<taskbar::Bar> const& bars,bool immediate) {
        auto now=Clock::now();
        if (!immediate && now<next) return;

        std::lock_guard guard(lock);
        std::erase_if(samples,[&](auto const& s){
            return now-s.taken>std::chrono::seconds(3) || std::none_of(bars.begin(),bars.end(),
                [&](auto const& b){return b.sameLayout(s.bar);});
        });
        pending=bars;
        next=now+std::chrono::milliseconds(500);
        ready.notify_one();
    }
    bool refine(taskbar::Bar const& bar,taskbar::Controls& controls) {
        std::lock_guard guard(lock);
        for (auto const& sample:samples) {
            if (!sample.bar.sameLayout(bar) || Clock::now()-sample.taken>std::chrono::seconds(3)) continue;
            auto const& measured=sample.controls;
            controls.start=measured.start;
            controls.occupied.insert(controls.occupied.end(),measured.occupied.begin(),measured.occupied.end());
            controls.hasButtons=measured.hasButtons;
            return true;
        }
        return false;
    }
};
class Probe {
    std::shared_ptr<ProbeState> state=std::make_shared<ProbeState>();
    std::thread worker;
public:
#ifdef TASKBAR_TEST_HOST
    void simulateHang(HANDLE started) {state->stallStarted=started;}
#endif
    void request(std::vector<taskbar::Bar> const& bars,bool immediate) {
        if (!worker.joinable() && !bars.empty()) {
            worker=std::thread([s=state] {
                s->run();
                s->finished.set_value();
            });
        }
        state->request(bars,immediate);
    }
    bool refine(taskbar::Bar const& b,taskbar::Controls& c) {return state->refine(b,c);}
    ~Probe() {
        if (!worker.joinable()) return;
        {std::lock_guard guard(state->lock);state->stopping=true;}
        state->ready.notify_one();
        // Broken providers can ignore COM timeouts. The thread owns all of
        // its state and cannot touch the GUI or publish after shutdown.
        if (state->finished.get_future().wait_for(std::chrono::milliseconds(150))==std::future_status::ready)
            worker.join();
        else worker.detach();
    }
};
}

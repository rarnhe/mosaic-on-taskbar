#pragma once
#include "../taskbar/native.h"
#include <winrt/base.h>
#include <uiautomationclient.h>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace watcher {
// This client is used only in the MTA. Cache a whole taskbar in one cross-
// process query; never fetch names, window titles or the displayed text.
class Automation {
    winrt::com_ptr<IUIAutomation> client;
    winrt::com_ptr<IUIAutomationCondition> condition;
    winrt::com_ptr<IUIAutomationCacheRequest> cache;
public:
    Automation() {
        winrt::check_hresult(CoCreateInstance(__uuidof(CUIAutomation),nullptr,CLSCTX_INPROC_SERVER,
            __uuidof(IUIAutomation),client.put_void()));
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
            const bool start=id==L"StartButton";
            const bool task=id==L"TaskListButton" || id==L"TaskListLabeledButton";
            const bool known=task || id==L"SearchBox" || id==L"SearchButton" ||
                id==L"TaskViewButton" || id==L"WidgetsButton" || id==L"SystemTrayFrame";
            SysFreeString(name);
            if (start) result.start=r;
            else if (known || type==UIA_ButtonControlTypeId || type==UIA_EditControlTypeId ||
                     type==UIA_ListItemControlTypeId || type==UIA_TabItemControlTypeId ||
                     type==UIA_MenuItemControlTypeId || type==UIA_SplitButtonControlTypeId) {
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
class Probe {
    using Clock=std::chrono::steady_clock;
    std::mutex lock;
    std::condition_variable ready;
    bool stopping=false;
    std::vector<taskbar::Bar> pending;
    std::vector<Sample> samples;
    Clock::time_point next{};
    std::thread worker;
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
                    if (!taskbar::validOwner(bar)) continue;
                    try {
                        if (!api) api=std::make_unique<Automation>();
                        auto time=Clock::now();
                        auto controls=api->read(bar);
                        std::lock_guard guard(lock);
                        std::erase_if(samples,[&](auto const& s){return s.bar.window==bar.window;});
                        samples.push_back({bar,std::move(controls),time});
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
        if (!worker.joinable() && !bars.empty()) worker=std::thread([this]{run();});
        std::lock_guard guard(lock);
        std::erase_if(samples,[&](auto const& s){
            return now-s.taken>std::chrono::seconds(2) || std::none_of(bars.begin(),bars.end(),
                [&](auto const& b){return b.sameLayout(s.bar);});
        });
        pending=bars;
        next=now+std::chrono::milliseconds(500);
        ready.notify_one();
    }
    bool refine(taskbar::Bar const& bar,taskbar::Controls& controls) {
        std::lock_guard guard(lock);
        for (auto const& sample:samples) {
            if (!sample.bar.sameLayout(bar) || Clock::now()-sample.taken>std::chrono::seconds(2)) continue;
            auto const& measured=sample.controls;
            controls.start=measured.start;
            controls.occupied.insert(controls.occupied.end(),measured.occupied.begin(),measured.occupied.end());
            controls.hasButtons=measured.hasButtons;
            return true;
        }
        return false;
    }
    ~Probe() {
        if (!worker.joinable()) return;
        {std::lock_guard guard(lock);stopping=true;}
        ready.notify_one();
        worker.join();
    }
};
}

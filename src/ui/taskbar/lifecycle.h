#pragma once
#include "match.h"
#include <map>
#include <memory>
#include <mutex>
#include <string_view>

namespace taskbar {
// Only plain window data and opaque leases cross dispatcher boundaries.
// A window survives a template unload, visibility change or missing geometry.
struct TaskbarState {
    Bar bar;
    std::weak_ptr<int> observer;
    bool displayed=false;
    unsigned strength=0;
    const wchar_t* source=L"none";
};
struct Assignment {
    Match identity;
    unsigned count=0;
    const wchar_t* source=L"none";
};
class Lifecycle {
    std::mutex mutex;
    std::map<uintptr_t,TaskbarState> windows;
    using Clock=std::chrono::steady_clock;
    Clock::time_point sampled{};
    std::vector<NativeStart> starts;
    std::map<uintptr_t,std::vector<layout::Box>> buttons;

    static void detach(TaskbarState& s) {
        s.observer.reset();
        s.displayed=false;
        s.strength=0;
        s.source=L"none";
    }
    // Optional legacy heuristic. Never run after a conflicting direct observation.
    Match remainingCandidate(std::vector<Bar> const& bars,Evidence const& e) const {
        const Bar* only=nullptr;
        for (auto const& b:bars) {
            if (!windows.at(b.window).observer.expired()) continue;
            if (!sizeMatches(b.client,e.host,e.scale,1) &&
                !sizeMatches(b.client,e.island,e.scale,2)) continue;
            if (only) return {};
            only=&b;
        }
        if (only) return {*only,L"unique-remaining"};
        return {};
    }
public:
    const Clock::time_point started=Clock::now();
    struct Progress { unsigned active=0,bound=0,shown=0; };
    Progress progress(std::shared_ptr<int> const& lease={},bool shown=false) {
        std::lock_guard lock(mutex);
        Progress p;
        for (auto& entry:windows) {
            auto& s=entry.second;
            if (!s.bar.active) continue;
            ++p.active;
            if (auto observer=s.observer.lock()) {
                ++p.bound;
                if (observer==lease) s.displayed=shown;
                if (s.displayed) ++p.shown;
            }
        }
        return p;
    }
    std::vector<Bar> missing(unsigned thread) {
        std::lock_guard lock(mutex);
        std::vector<Bar> result;
        for (auto const& entry:windows) {
            auto const& s=entry.second;
            if (s.bar.active && s.bar.thread==thread && s.observer.expired())
                result.push_back(s.bar);
        }
        return result;
    }
    std::optional<layout::Box> sampledStart(Bar const& bar,std::vector<layout::Box>& controls) {
        std::lock_guard lock(mutex);
        if (Clock::now()-sampled<std::chrono::seconds(3))
            for (auto const& item:starts)
                if (sameBar(item.bar,bar) && sameRect(item.bar.client,bar.client,1) &&
                    item.bar.bridge==bar.bridge && item.bar.startWindow==bar.startWindow &&
                    (!bar.startWindow || sameRect(item.bar.startRect,bar.startRect,2))) {
                    auto it=buttons.find(bar.window);
                    if (it!=buttons.end()) controls.insert(controls.end(),it->second.begin(),it->second.end());
                    return item.screen;
                }
        return {};
    }
    void publishStarts(std::vector<NativeStart> snapshot,
                       std::map<uintptr_t,std::vector<layout::Box>> obstacles={}) {
        std::lock_guard lock(mutex);
        buttons=std::move(obstacles);
        starts=std::move(snapshot);
        sampled=Clock::now();
    }
    // Called by the native receiver even when no XAML targets are loaded.
    void refresh(std::vector<Bar> const& snapshot) {
        std::lock_guard lock(mutex);
        std::erase_if(windows,[&](auto const& entry) {
            return std::none_of(snapshot.begin(),snapshot.end(),[&](auto const& b){
                return b.window==entry.first;
            });
        });
        for (auto const& b:snapshot) {
            auto& s=windows[b.window];
            if (!sameBar(s.bar,b) || s.bar.thread!=b.thread || !b.active ||
                (s.bar.bridge && s.bar.bridge!=b.bridge)) detach(s);
            s.bar=b;
        }
    }
    Assignment bind(std::shared_ptr<int> const& token,Evidence const& e,unsigned thread,
                    bool allowElimination=false) {
        std::lock_guard lock(mutex);
        std::vector<Bar> bars;
        TaskbarState* current=nullptr;
        for (auto& [id,s]:windows) {
            if (!s.bar.active) continue;
            if (!allowElimination && std::wstring_view(s.source)==L"unique-remaining") detach(s);
            auto b=s.bar;
            b.sameThread=thread && b.thread==thread;
            bars.push_back(b);
            if (s.observer.lock()==token) current=&s;
        }
        Assignment out;
        out.count=static_cast<unsigned>(bars.size());
        auto& match=out.identity;
        // Never let a stale snapshot redirect a known Island to another bar.
        if (e.window && std::none_of(bars.begin(),bars.end(),[&](auto const& b){return b.window==e.window;})) {
            if (current) detach(*current);
            match.method=L"waiting-for-island-hwnd";
            return out;
        }
        if (!e.window) {
            if (!current || current->strength<6) match=pointerMatch(bars,e);
            if (!match.bar && current && current->strength>=4)
                match={current->bar,L"cached"};
            if (!match.bar) match=nativeStartMatch(bars,e,starts,true);
            if (!match.bar && Clock::now()-sampled<std::chrono::seconds(2))
                match=nativeStartMatch(bars,e,starts);
        }
        if (!match.bar) match=identify(bars,e,current?std::optional<Bar>{current->bar}:std::nullopt);
        // A single taskbar can host a clipped Grid with no size match.
        if (!match.bar && bars.size()==1 && !match.votes && !e.window)
            match={bars.front(),L"single-window"};
        if (allowElimination && !match.bar && !match.votes && !e.window)
            match=remainingCandidate(bars,e);
        if (!match.bar) return out;
        auto& target=windows.at(match.bar->window);
        const std::wstring_view method=match.method;
        const unsigned strength=(method==L"island-hwnd" || method==L"bridge-hwnd")?6u:method==L"pointer-hwnd"?5u:
                                (method==L"native-start" || method==L"start-hwnd")?4u:method==L"physical-center"?3u:
                                method==L"unique-remaining"?1u:2u;
        if (current!=&target) {
            if (!target.observer.expired() && target.strength>=strength) {
                if (current && strength<6) {
                    out.identity={current->bar,L"cached"};
                    out.source=current->source;
                    return out;
                }
                if (current) detach(*current);
                match={{},L"already-bound"};
                return out;
            }
            if (current) detach(*current);
            target.displayed=false;
            target.observer=token;
            target.strength=strength;
            target.source=match.method;
        } else if (method!=L"cached" && strength>target.strength) {
            target.strength=strength;
            target.source=match.method;
        }
        out.source=target.source;
        return out;
    }
};
}

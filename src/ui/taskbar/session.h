#pragma once
#include <chrono>
#include <mutex>

namespace taskbar {
// XAML references stay on their owning dispatcher. A replacement primary
// takes over immediately; a late unload from the old root cannot stop it.
class Session {
    using Clock=std::chrono::steady_clock;
    std::mutex mutex;
    const void* leader=nullptr;
    Clock::time_point seen{};
public:
    bool observe(const void* key,bool primary,bool hasStart,Clock::time_point now) {
        std::lock_guard guard(mutex);
        if (primary && hasStart) {leader=key;seen=now;}
        else if (leader==key || now-seen>std::chrono::seconds(2)) leader=nullptr;
        return leader!=nullptr;
    }
    void remove(const void* key) {
        std::lock_guard guard(mutex);
        if (leader==key) leader=nullptr;
    }
};
inline Session session;
}

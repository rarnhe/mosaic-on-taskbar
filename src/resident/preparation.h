#pragma once
#include "../composition/scene.h"
#include <condition_variable>
#include <thread>
#include <mutex>
#include <map>

namespace resident {
using Scenes=std::map<unsigned,taskbar_visual::Scene>;
using Results=std::map<unsigned,taskbar_visual::PreparedScene>;
class Preparation {
    std::mutex mutex;
    std::condition_variable ready;
    Scenes requested;
    std::shared_ptr<const Results> result;
    uint64_t generation=0;
    bool stopped=false;
    DWORD ui=GetCurrentThreadId();
    std::thread worker;
    void run() {
        winrt::init_apartment();
        std::unique_lock lock(mutex);
        uint64_t seen=0;
        for (;;) {
            ready.wait(lock,[&]{return stopped || seen!=generation;});
            if (stopped) break;
            seen=generation;
            auto batch=requested;
            if (batch.empty()) {
                glyphs::Cache<taskbar_visual::NormalRaster>::current().clear();
                glyphs::Cache<mosaic::Raster>::current().clear();
            }
            auto output=std::make_shared<Results>();
            for (auto const& [slot,scene]:batch) {
                lock.unlock();
#ifdef TASKBAR_TEST_HOST
                if (scene.content.title==L"slow-fixture") {
                    winrt::handle signal{OpenEventW(EVENT_MODIFY_STATE,FALSE,L"Local\\Mosaic.Test.Slow")};
                    if (signal) SetEvent(signal.get());
                    Sleep(800);
                }
#endif
                try { output->emplace(slot,taskbar_visual::prepare(scene)); }
                catch (...) {} // isolate a malformed glyph to its slot
                lock.lock();
                if (stopped || seen!=generation) break;
            }
            if (!stopped && seen==generation) {
                result=std::move(output);
                PostThreadMessageW(ui,WM_APP+72,0,0);
            }
        }
        lock.unlock();
        winrt::uninit_apartment();
    }
public:
    std::shared_ptr<const Results> submit(Scenes batch) {
        std::lock_guard lock(mutex);
        if (!worker.joinable() && !batch.empty())
            worker=std::thread([this]{try {run();} catch (...) {}});
        if (batch!=requested) {
            ++generation;
            requested=std::move(batch);
            result.reset();
            ready.notify_one();
        }
        return result;
    }
    ~Preparation() {
        {std::lock_guard lock(mutex);stopped=true;}
        ready.notify_one();
        if (worker.joinable()) worker.join();
    }
};
}

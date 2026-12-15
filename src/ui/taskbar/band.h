#pragma once
#include "intervals.h"
#include "../mosaic/sampling.h"
#include <chrono>
#include <map>
#include <mutex>
#include <utility>

namespace taskbar {
// Physical desktop origin orders taskbars. All other coordinates below are
// local to a clipped Canvas. Never pass XAML objects across apartments.
using Origin=std::pair<long,long>;
struct Section {
    double along,cross,length,thickness,scale;
    bool vertical;
    bool operator==(Section const&) const = default;
    layout::Box box() const {return layout::flow({along,cross,length,thickness},vertical);}
    unsigned rows() const {return mosaic::gridRows(std::floor(thickness*scale+1e-6));}
    unsigned columns() const {
        if (!rows()) return 0;
        // A final dot needs two pixels; no trailing separator at a clip.
        return static_cast<unsigned>(std::floor((length*scale+mosaic::pitch-mosaic::dot+1e-6)/mosaic::pitch));
    }
};
struct Slice {
    Section area;
    double offset;
    unsigned column;
};
struct Plan {
    std::vector<Slice> local;
    double length=0;
    unsigned columns=0,rows=0;
};
class Band {
public:
    using Clock=std::chrono::steady_clock;
private:
    struct Entry {
        const void* owner;
        std::vector<Section> sections;
        Clock::time_point seen;
    };
    std::mutex mutex;
    std::map<Origin,Entry> bars;
public:
    void remove(const void* key) {
        std::lock_guard guard(mutex);
        std::erase_if(bars,[&](auto const& item){return item.second.owner==key;});
    }
    Plan publish(const void* key,Origin position,std::vector<Section> const& sections,
                 Clock::time_point now=Clock::now()) {
        std::lock_guard guard(mutex);
        std::erase_if(bars,[&](auto const& item){
            return now-item.second.seen>std::chrono::seconds(2) ||
                (item.second.owner==key && item.first!=position);
        });
        auto [it,added]=bars.try_emplace(position,Entry{key,sections,now});
        auto& current=it->second;
        if (current.owner!=key) return {}; // one mount per taskbar
        if (!added) {
            current.seen=now;
            if (current.sections!=sections) current.sections=sections;
        }
        Plan plan;
        for (auto const& item:bars) {
            auto const& bar=item.second;
            for (auto const& area:bar.sections) {
                if (bar.owner==key) plan.local.push_back({area,plan.length,plan.columns});
                plan.length+=area.length;
                if (auto n=area.columns()) {
                    plan.columns+=n;
                    plan.rows=plan.rows?(std::min)(plan.rows,area.rows()):area.rows();
                }
            }
        }
        return plan;
    }
};
inline Band band;
}

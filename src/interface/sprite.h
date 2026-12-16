#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <vector>

namespace taskbar_ipc {
// Aseprite-style atlas rectangles and millisecond frame durations.
// Data model only: no asset loader, decoder, GPU texture or IPC renderer.
struct SpriteFrame {uint32_t x,y,width,height,durationMs;};
struct SpriteClip {
    uint32_t atlasWidth=0,atlasHeight=0;
    bool loop=true;
    std::vector<SpriteFrame> frames;
    std::optional<uint64_t> duration() const {
        if (!atlasWidth || !atlasHeight || atlasWidth>16384 || atlasHeight>16384 ||
            frames.empty() || frames.size()>4096) return {};
        uint64_t total=0;
        for (auto const& f:frames) {
            if (!f.width || !f.height || !f.durationMs || f.durationMs>600000 ||
                f.x>=atlasWidth || f.y>=atlasHeight ||
                f.width>atlasWidth-f.x || f.height>atlasHeight-f.y) return {};
            total+=f.durationMs;
        }
        return total;
    }
    std::optional<size_t> frameAt(uint64_t elapsedMs) const {
        auto total=duration();if (!total) return {};
        if (loop) elapsedMs%=*total;
        else if (elapsedMs>=*total) return frames.size()-1;
        for (size_t i=0;i<frames.size();++i) {
            if (elapsedMs<frames[i].durationMs) return i;
            elapsedMs-=frames[i].durationMs;
        }
        return {};
    }
};
}

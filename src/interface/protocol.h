#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <optional>
#include <vector>
#include <span>
#include <cstring>
#include <utility>

namespace taskbar_ipc {
inline constexpr wchar_t windowClass[]=L"MosaicOnTaskbar.Display.v1";
inline constexpr ULONG_PTR textMessage=0x57535431; // legacy single text
inline constexpr ULONG_PTR displayMessage=0x57535432; // legacy display
inline constexpr ULONG_PTR packetMessage=0x3242544d; // MTB2
inline constexpr uint16_t packetVersion=1;
enum class PacketKind : uint16_t {clear=0,normal=1,mosaic=2,sprite=3};
inline constexpr size_t headerBytes=8;
inline constexpr size_t maxUnits=512; // UTF-16 code units, excluding terminator

inline bool valid(std::wstring_view value) {
    if (value.size()>maxUnits) return false;
    for (size_t i=0;i<value.size();++i) {
        const auto c=static_cast<unsigned>(value[i]);
        if (c<32 || (c>=0x7f && c<=0x9f)) return false;
        if (c>=0xd800 && c<=0xdbff) {
            if (++i==value.size()) return false;
            const auto low=static_cast<unsigned>(value[i]);
            if (low<0xdc00 || low>0xdfff) return false;
        } else if (c>=0xdc00 && c<=0xdfff) return false;
    }
    return true;
}
// nativeText is the empty state and legacy single-text input.
enum class Mode : wchar_t { nativeText=0, normal=1, mosaic=2 };
struct Display {
    Mode mode=Mode::nativeText;
    std::wstring title, message;
    bool empty() const { return title.empty() && message.empty(); }
    bool operator==(Display const&) const = default;
};
inline bool validDisplay(Display const& d) {
    return (d.mode==Mode::normal || d.mode==Mode::mosaic) &&
        valid(d.title) && valid(d.message) && (d.mode!=Mode::mosaic || d.message.empty());
}

inline constexpr size_t maxPayload=4+4*maxUnits;
inline void put16(std::vector<uint8_t>& out,uint16_t value) {
    out.push_back(uint8_t(value));out.push_back(uint8_t(value>>8));
}
inline void put32(std::vector<uint8_t>& out,uint32_t value) {
    put16(out,uint16_t(value));put16(out,uint16_t(value>>16));
}
inline uint16_t get16(std::span<const uint8_t> bytes,size_t pos) {
    return uint16_t(bytes[pos])|(uint16_t(bytes[pos+1])<<8);
}
inline uint32_t get32(std::span<const uint8_t> bytes,size_t pos) {
    return uint32_t(get16(bytes,pos))|(uint32_t(get16(bytes,pos+2))<<16);
}
inline std::vector<uint8_t> encodePacket(Display const& value) {
    const bool clear=value==Display{};
    if (!clear && !validDisplay(value)) return {};
    const auto kind=clear?PacketKind::clear:value.mode==Mode::normal?PacketKind::normal:PacketKind::mosaic;
    std::vector<uint8_t> result;
    const size_t length=clear?0:4+2*(value.title.size()+value.message.size());
    result.reserve(headerBytes+length);
    put16(result,packetVersion);put16(result,static_cast<uint16_t>(kind));put32(result,static_cast<uint32_t>(length));
    if (!clear) {
        for (auto const& field:{&value.title,&value.message}) {
            put16(result,static_cast<uint16_t>(field->size()));
            for (auto unit:*field) put16(result,static_cast<uint16_t>(unit));
        }
    }
    return result;
}
// Fixed-width little-endian wire fields, no pointers, padding or native struct ABI.
// Unknown types/versions are rejected before changing display state.
inline std::optional<Display> decodePacket(std::span<const uint8_t> bytes) {
    if (bytes.size()<headerBytes || bytes.size()>headerBytes+maxPayload ||
        get16(bytes,0)!=packetVersion || get32(bytes,4)!=bytes.size()-headerBytes) return {};
    const auto kind=static_cast<PacketKind>(get16(bytes,2));
    if (kind==PacketKind::clear) return bytes.size()==headerBytes?std::optional<Display>{Display{}}:std::nullopt;
    if (kind!=PacketKind::normal && kind!=PacketKind::mosaic) return {}; // sprite reserved
    Display result{kind==PacketKind::normal?Mode::normal:Mode::mosaic,L"",L""};
    size_t pos=headerBytes;
    for (auto* field:{&result.title,&result.message}) {
        if (bytes.size()-pos<2) return {};
        const auto units=get16(bytes,pos);pos+=2;
        if (units>maxUnits || bytes.size()-pos<size_t(units)*2) return {};
        field->reserve(units);
        for (unsigned i=0;i<units;++i,pos+=2) field->push_back(static_cast<wchar_t>(get16(bytes,pos)));
    }
    if (pos!=bytes.size() || !validDisplay(result)) return {};
    return result;
}
inline std::optional<Display> decodeLegacy(COPYDATASTRUCT const& data) {
    if (data.cbData<sizeof(wchar_t) || data.cbData>(2*maxUnits+3)*sizeof(wchar_t) ||
        data.cbData%sizeof(wchar_t)) return {};
    std::wstring next(data.cbData/sizeof(wchar_t),L'\0');
    std::memcpy(next.data(),data.lpData,data.cbData);
    if (next.back()!=L'\0') return {};
    Display result;
    if (data.dwData==textMessage) {
        next.pop_back();if (!valid(next)) return {};
        result.title=std::move(next);
    } else if (data.dwData==displayMessage) {
        if (next.size()<3) return {};
        result.mode=static_cast<Mode>(next[0]);
        auto split=next.find(L'\0',1);
        if (split==std::wstring::npos || split==next.size()-1) return {};
        result.title=next.substr(1,split-1);result.message=next.substr(split+1,next.size()-split-2);
        if (!validDisplay(result)) return {};
    } else return {};
    return result;
}
inline std::optional<Display> decode(COPYDATASTRUCT const* data) {
    if (!data || !data->lpData) return {};
    if (data->dwData==packetMessage)
        return decodePacket({static_cast<const uint8_t*>(data->lpData),data->cbData});
    return decodeLegacy(*data);
}
}

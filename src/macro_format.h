#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mw {

/*
 * MacroWorks Recording Format (.mwr) v1
 * -------------------------------------
 * All integers are stored in little-endian byte order.
 *
 * Header (32 bytes):
 *   [0..3]   char     magic[4]                = "MWR1"
 *   [4..5]   uint16_t version                 = 1
 *   [6..7]   uint16_t flags                   = bit 0 (0x0001): Zstandard compressed payload
 *   [8..15]  uint64_t event_count             = number of MacroEvent records
 *   [16..23] uint64_t uncompressed_size       = exact byte length of uncompressed payload (event_count * 24)
 *   [24..27] uint32_t payload_crc32           = IEEE 802.3 CRC32 of the uncompressed payload
 *   [28..31] uint32_t reserved                = 0
 *
 * Payload (uncompressed: 24 bytes per event):
 *   [0..7]   uint64_t time_us                 = microseconds since recording start (monotonic)
 *   [8]      uint8_t  type                    = EventType
 *   [9]      uint8_t  flags                   = bit 0: extended key (LLKHF_EXTENDED)
 *   [10..11] uint16_t vk                      = Win32 virtual key code (for keyboard events)
 *   [12..13] uint16_t scan                    = hardware scan code (for keyboard events)
 *   [14..15] uint16_t reserved                = 0
 *   [16..19] int32_t  x                       = screen X (or wheel delta for MouseWheel/MouseHWheel)
 *   [20..23] int32_t  y                       = screen Y (0 for keyboard/wheel)
 */

enum class EventType : uint8_t {
    MouseMove   = 1,
    MouseLDown  = 2,
    MouseLUp    = 3,
    MouseRDown  = 4,
    MouseRUp    = 5,
    MouseMDown  = 6,
    MouseMUp    = 7,
    MouseX1Down = 8,
    MouseX1Up   = 9,
    MouseX2Down = 10,
    MouseX2Up   = 11,
    MouseWheel  = 12,
    MouseHWheel = 13,
    KeyDown     = 14,
    KeyUp       = 15,
};

constexpr uint8_t kEventFlagExtended = 0x01;

struct MacroEvent {
    uint64_t  time_us  = 0;
    EventType type     = EventType::MouseMove;
    uint8_t   flags    = 0;
    uint16_t  vk       = 0;
    uint16_t  scan     = 0;
    int32_t   x        = 0;
    int32_t   y        = 0;

    bool operator==(const MacroEvent& o) const noexcept {
        return time_us == o.time_us &&
               type == o.type &&
               flags == o.flags &&
               vk == o.vk &&
               scan == o.scan &&
               x == o.x &&
               y == o.y;
    }
    bool operator!=(const MacroEvent& o) const noexcept { return !(*this == o); }
};

struct MacroRecording {
    std::vector<MacroEvent> events;

    bool empty() const noexcept { return events.empty(); }
    size_t size() const noexcept { return events.size(); }

    uint64_t duration_us() const noexcept {
        return events.empty() ? 0 : events.back().time_us;
    }
};

struct SerializeResult {
    bool ok = false;
    std::vector<uint8_t> bytes;
    std::string error;
};

struct DeserializeResult {
    bool ok = false;
    MacroRecording recording;
    bool was_compressed = false;
    std::string error;
};

constexpr size_t kMwrHeaderSize = 32;
constexpr size_t kMwrEventSize  = 24;
constexpr uint16_t kMwrVersion  = 1;
constexpr uint16_t kMwrFlagZstd = 0x0001;
constexpr uint64_t kMaxEvents   = 20'000'000; // ~480 MB uncompressed safety cap

uint32_t compute_crc32(const uint8_t* data, size_t len) noexcept;
bool is_valid_event_type(uint8_t raw) noexcept;

SerializeResult serialize_macro(const MacroRecording& recording, bool compress_zstd, int zstd_level = 3);
DeserializeResult deserialize_macro(const uint8_t* data, size_t size);
DeserializeResult deserialize_macro(const std::vector<uint8_t>& data);

} // namespace mw

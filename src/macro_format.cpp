#include "macro_format.h"

#include <zstd.h>
#include <cstring>
#include <limits>

namespace mw {

namespace {

inline void write_u16(uint8_t* dst, uint16_t v) noexcept {
    dst[0] = static_cast<uint8_t>(v & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

inline void write_u32(uint8_t* dst, uint32_t v) noexcept {
    dst[0] = static_cast<uint8_t>(v & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    dst[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    dst[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

inline void write_i32(uint8_t* dst, int32_t v) noexcept {
    write_u32(dst, static_cast<uint32_t>(v));
}

inline void write_u64(uint8_t* dst, uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) {
        dst[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFFu);
    }
}

inline uint16_t read_u16(const uint8_t* src) noexcept {
    return static_cast<uint16_t>(src[0]) |
           (static_cast<uint16_t>(src[1]) << 8);
}

inline uint32_t read_u32(const uint8_t* src) noexcept {
    return static_cast<uint32_t>(src[0]) |
           (static_cast<uint32_t>(src[1]) << 8) |
           (static_cast<uint32_t>(src[2]) << 16) |
           (static_cast<uint32_t>(src[3]) << 24);
}

inline int32_t read_i32(const uint8_t* src) noexcept {
    return static_cast<int32_t>(read_u32(src));
}

inline uint64_t read_u64(const uint8_t* src) noexcept {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= (static_cast<uint64_t>(src[i]) << (i * 8));
    }
    return v;
}

} // namespace

uint32_t compute_crc32(const uint8_t* data, size_t len) noexcept {
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        initialized = true;
    }

    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

bool is_valid_event_type(uint8_t raw) noexcept {
    return raw >= static_cast<uint8_t>(EventType::MouseMove) &&
           raw <= static_cast<uint8_t>(EventType::KeyUp);
}

SerializeResult serialize_macro(const MacroRecording& recording, bool compress_zstd, int zstd_level) {
    SerializeResult res;
    if (recording.events.size() > kMaxEvents) {
        res.error = "Recording exceeds maximum supported event count.";
        return res;
    }

    const uint64_t event_count = static_cast<uint64_t>(recording.events.size());
    const uint64_t raw_size = event_count * kMwrEventSize;

    std::vector<uint8_t> raw_payload(static_cast<size_t>(raw_size));
    for (size_t i = 0; i < recording.events.size(); ++i) {
        const MacroEvent& ev = recording.events[i];
        uint8_t* p = raw_payload.data() + i * kMwrEventSize;
        write_u64(p + 0, ev.time_us);
        p[8] = static_cast<uint8_t>(ev.type);
        p[9] = ev.flags;
        write_u16(p + 10, ev.vk);
        write_u16(p + 12, ev.scan);
        write_u16(p + 14, 0);
        write_i32(p + 16, ev.x);
        write_i32(p + 20, ev.y);
    }

    const uint32_t crc = compute_crc32(raw_payload.data(), raw_payload.size());
    uint16_t flags = 0;
    std::vector<uint8_t> final_payload;

    if (compress_zstd && !raw_payload.empty()) {
        const size_t bound = ZSTD_compressBound(raw_payload.size());
        final_payload.resize(bound);
        const size_t csize = ZSTD_compress(
            final_payload.data(), final_payload.size(),
            raw_payload.data(), raw_payload.size(),
            zstd_level
        );
        if (ZSTD_isError(csize)) {
            res.error = std::string("Zstandard compression failed: ") + ZSTD_getErrorName(csize);
            return res;
        }
        final_payload.resize(csize);
        flags |= kMwrFlagZstd;
    } else {
        final_payload = std::move(raw_payload);
    }

    res.bytes.resize(kMwrHeaderSize + final_payload.size());
    uint8_t* h = res.bytes.data();
    h[0] = 'M'; h[1] = 'W'; h[2] = 'R'; h[3] = '1';
    write_u16(h + 4, kMwrVersion);
    write_u16(h + 6, flags);
    write_u64(h + 8, event_count);
    write_u64(h + 16, raw_size);
    write_u32(h + 24, crc);
    write_u32(h + 28, 0);

    if (!final_payload.empty()) {
        std::memcpy(res.bytes.data() + kMwrHeaderSize, final_payload.data(), final_payload.size());
    }

    res.ok = true;
    return res;
}

DeserializeResult deserialize_macro(const uint8_t* data, size_t size) {
    DeserializeResult res;
    if (!data || size < kMwrHeaderSize) {
        res.error = "File is too small to be a valid MacroWorks (.mwr) recording.";
        return res;
    }

    if (data[0] != 'M' || data[1] != 'W' || data[2] != 'R' || data[3] != '1') {
        res.error = "Invalid file signature. Expected a MacroWorks (.mwr) file.";
        return res;
    }

    const uint16_t version = read_u16(data + 4);
    if (version != kMwrVersion) {
        res.error = "Unsupported MacroWorks file version (" + std::to_string(version) + ").";
        return res;
    }

    const uint16_t flags = read_u16(data + 6);
    if ((flags & ~kMwrFlagZstd) != 0) {
        res.error = "Unsupported flags in MacroWorks file header.";
        return res;
    }

    const uint64_t event_count = read_u64(data + 8);
    const uint64_t uncompressed_size = read_u64(data + 16);
    const uint32_t expected_crc = read_u32(data + 24);
    const uint32_t reserved = read_u32(data + 28);

    if (reserved != 0) {
        res.error = "Corrupted header (unexpected reserved field).";
        return res;
    }

    if (event_count > kMaxEvents) {
        res.error = "Recording exceeds maximum allowed event count.";
        return res;
    }

    if (uncompressed_size != event_count * kMwrEventSize) {
        res.error = "Corrupted header (payload size does not match event count).";
        return res;
    }

    const uint8_t* payload_ptr = data + kMwrHeaderSize;
    const size_t payload_bytes = size - kMwrHeaderSize;
    const bool compressed = (flags & kMwrFlagZstd) != 0;
    res.was_compressed = compressed;

    std::vector<uint8_t> raw_payload;
    if (compressed) {
        if (uncompressed_size == 0) {
            if (payload_bytes != 0) {
                res.error = "Corrupted compressed empty recording.";
                return res;
            }
        } else {
            const unsigned long long frame_size = ZSTD_getFrameContentSize(payload_ptr, payload_bytes);
            if (frame_size == ZSTD_CONTENTSIZE_ERROR) {
                res.error = "Corrupted Zstandard compressed stream.";
                return res;
            }
            if (frame_size != ZSTD_CONTENTSIZE_UNKNOWN && frame_size != uncompressed_size) {
                res.error = "Compressed payload size mismatch.";
                return res;
            }
            raw_payload.resize(static_cast<size_t>(uncompressed_size));
            const size_t dsize = ZSTD_decompress(
                raw_payload.data(), raw_payload.size(),
                payload_ptr, payload_bytes
            );
            if (ZSTD_isError(dsize)) {
                res.error = std::string("Zstandard decompression failed: ") + ZSTD_getErrorName(dsize);
                return res;
            }
            if (dsize != uncompressed_size) {
                res.error = "Decompressed payload size mismatch.";
                return res;
            }
        }
    } else {
        if (payload_bytes != uncompressed_size) {
            res.error = "Truncated or oversized recording payload.";
            return res;
        }
        raw_payload.assign(payload_ptr, payload_ptr + payload_bytes);
    }

    const uint32_t actual_crc = compute_crc32(raw_payload.data(), raw_payload.size());
    if (actual_crc != expected_crc) {
        res.error = "Checksum mismatch — the recording file is corrupted.";
        return res;
    }

    res.recording.events.reserve(static_cast<size_t>(event_count));
    for (uint64_t i = 0; i < event_count; ++i) {
        const uint8_t* p = raw_payload.data() + static_cast<size_t>(i) * kMwrEventSize;
        if (!is_valid_event_type(p[8])) {
            res.error = "Recording contains an unrecognized event type.";
            res.recording.events.clear();
            return res;
        }
        if ((p[9] & ~kEventFlagExtended) != 0) {
            res.error = "Recording contains invalid event flags.";
            res.recording.events.clear();
            return res;
        }
        MacroEvent ev;
        ev.time_us = read_u64(p + 0);
        ev.type    = static_cast<EventType>(p[8]);
        ev.flags   = p[9];
        ev.vk      = read_u16(p + 10);
        ev.scan    = read_u16(p + 12);
        ev.x       = read_i32(p + 16);
        ev.y       = read_i32(p + 20);
        res.recording.events.push_back(ev);
    }

    res.ok = true;
    return res;
}

DeserializeResult deserialize_macro(const std::vector<uint8_t>& data) {
    return deserialize_macro(data.data(), data.size());
}

} // namespace mw

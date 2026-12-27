#include "macro_format.h"
#include "settings.h"
#include "data_folder.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_passed = 0;
int g_failed = 0;

#define EXPECT(cond, msg) do { \
    if (cond) { \
        ++g_passed; \
    } else { \
        ++g_failed; \
        std::cerr << "[FAIL] " << __func__ << " (" << __LINE__ << "): " << (msg) << "\n"; \
    } \
} while (0)

void test_all_event_types_roundtrip() {
    mw::MacroRecording rec;
    uint64_t t = 0;
    const auto add = [&](mw::EventType type, int32_t x, int32_t y, uint16_t vk = 0, uint16_t scan = 0, uint8_t flags = 0) {
        t += 1250;
        rec.events.push_back(mw::MacroEvent{ t, type, flags, vk, scan, x, y });
    };

    // Include negative coordinates (multi-monitor left/top displays) and all 15 event types
    add(mw::EventType::MouseMove,   -1920, -240);
    add(mw::EventType::MouseLDown,   100,   200);
    add(mw::EventType::MouseLUp,     100,   200);
    add(mw::EventType::MouseRDown,   350,   420);
    add(mw::EventType::MouseRUp,     350,   420);
    add(mw::EventType::MouseMDown,   500,   500);
    add(mw::EventType::MouseMUp,     500,   500);
    add(mw::EventType::MouseX1Down,  600,   600);
    add(mw::EventType::MouseX1Up,    600,   600);
    add(mw::EventType::MouseX2Down,  610,   610);
    add(mw::EventType::MouseX2Up,    610,   610);
    add(mw::EventType::MouseWheel,   120,     0);
    add(mw::EventType::MouseHWheel, -120,     0);
    add(mw::EventType::KeyDown,        0,     0, 0x11, 0x1D, 0);                        // Ctrl
    add(mw::EventType::KeyDown,        0,     0, 'C',  0x2E, 0);                        // C
    add(mw::EventType::KeyUp,          0,     0, 'C',  0x2E, 0);
    add(mw::EventType::KeyUp,          0,     0, 0x11, 0x1D, 0);
    add(mw::EventType::KeyDown,        0,     0, 0x26, 0x48, mw::kEventFlagExtended);   // Up arrow (extended)
    add(mw::EventType::KeyUp,          0,     0, 0x26, 0x48, mw::kEventFlagExtended);

    for (bool compress : { false, true }) {
        const auto ser = mw::serialize_macro(rec, compress);
        EXPECT(ser.ok, compress ? "compressed serialize ok" : "uncompressed serialize ok");
        EXPECT(ser.bytes.size() >= mw::kMwrHeaderSize, "header present");

        const auto dec = mw::deserialize_macro(ser.bytes);
        EXPECT(dec.ok, compress ? "compressed deserialize ok" : "uncompressed deserialize ok");
        EXPECT(dec.was_compressed == compress, "compression flag preserved");
        EXPECT(dec.recording.events.size() == rec.events.size(), "event count exact match");
        EXPECT(dec.recording.events == rec.events, "bit-exact event round-trip");
    }
}

void test_empty_recording_roundtrip() {
    mw::MacroRecording empty;
    for (bool compress : { false, true }) {
        const auto ser = mw::serialize_macro(empty, compress);
        EXPECT(ser.ok, "empty serialize ok");
        const auto dec = mw::deserialize_macro(ser.bytes);
        EXPECT(dec.ok, "empty deserialize ok");
        EXPECT(dec.recording.empty(), "empty recording stays empty");
    }
}

void test_large_macro_compression_and_speed() {
    mw::MacroRecording big;
    const size_t N = 100'000;
    big.events.reserve(N);

    uint64_t t = 0;
    int32_t x = 960, y = 540;
    for (size_t i = 0; i < N; ++i) {
        t += 1000 + (i % 7) * 250; // ~1ms mouse polling
        if ((i % 250) == 0) {
            big.events.push_back(mw::MacroEvent{ t, mw::EventType::MouseLDown, 0, 0, 0, x, y });
        } else if ((i % 250) == 1) {
            big.events.push_back(mw::MacroEvent{ t, mw::EventType::MouseLUp, 0, 0, 0, x, y });
        } else if ((i % 500) == 10) {
            big.events.push_back(mw::MacroEvent{ t, mw::EventType::KeyDown, 0, 'A', 0x1E, 0, 0 });
        } else if ((i % 500) == 15) {
            big.events.push_back(mw::MacroEvent{ t, mw::EventType::KeyUp, 0, 'A', 0x1E, 0, 0 });
        } else {
            x += ((i % 3) == 0) ? 1 : 0;
            y += ((i % 5) == 0) ? -1 : 0;
            big.events.push_back(mw::MacroEvent{ t, mw::EventType::MouseMove, 0, 0, 0, x, y });
        }
    }

    const auto raw = mw::serialize_macro(big, false);
    EXPECT(raw.ok, "100k uncompressed serialize ok");

    const auto t0 = std::chrono::steady_clock::now();
    const auto zst = mw::serialize_macro(big, true);
    const auto t1 = std::chrono::steady_clock::now();
    const auto dec = mw::deserialize_macro(zst.bytes);
    const auto t2 = std::chrono::steady_clock::now();

    EXPECT(zst.ok, "100k compressed serialize ok");
    EXPECT(dec.ok, "100k compressed deserialize ok");
    EXPECT(dec.recording.events == big.events, "100k bit-exact round-trip");
    EXPECT(zst.bytes.size() < raw.bytes.size() / 2, "zstd achieves >2x compression on 100k macro");

    const double encMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double decMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    const double ratio = static_cast<double>(raw.bytes.size()) / static_cast<double>(zst.bytes.size());
    std::cout << "  [Benchmark 100k events] raw=" << raw.bytes.size()
              << " B, zstd=" << zst.bytes.size()
              << " B (" << std::fixed << std::setprecision(2) << ratio << "x), "
              << "encode=" << encMs << " ms, decode=" << decMs << " ms\n";
}

void test_corrupted_file_rejection() {
    mw::MacroRecording rec;
    rec.events.push_back(mw::MacroEvent{ 500, mw::EventType::MouseMove, 0, 0, 0, 10, 20 });
    rec.events.push_back(mw::MacroEvent{ 900, mw::EventType::KeyDown, 0, 'X', 0x2D, 0, 0 });

    const auto raw = mw::serialize_macro(rec, false);
    const auto zst = mw::serialize_macro(rec, true);

    // 1. Too small / truncated header
    {
        std::vector<uint8_t> tiny = { 'M', 'W', 'R', '1' };
        EXPECT(!mw::deserialize_macro(tiny).ok, "reject truncated header");
    }
    // 2. Bad magic
    {
        auto bad = raw.bytes;
        bad[0] = 'X';
        EXPECT(!mw::deserialize_macro(bad).ok, "reject bad magic");
    }
    // 3. Unsupported version
    {
        auto bad = raw.bytes;
        bad[4] = 99;
        EXPECT(!mw::deserialize_macro(bad).ok, "reject unsupported version");
    }
    // 4. Unsupported flags
    {
        auto bad = raw.bytes;
        bad[6] = 0x04;
        EXPECT(!mw::deserialize_macro(bad).ok, "reject unsupported flags");
    }
    // 5. Reserved bytes non-zero
    {
        auto bad = raw.bytes;
        bad[28] = 1;
        EXPECT(!mw::deserialize_macro(bad).ok, "reject corrupted reserved field");
    }
    // 6. Truncated payload
    {
        auto bad = raw.bytes;
        bad.pop_back();
        EXPECT(!mw::deserialize_macro(bad).ok, "reject truncated uncompressed payload");
    }
    // 7. CRC32 bit flip
    {
        auto bad = raw.bytes;
        bad.back() ^= 0x01;
        EXPECT(!mw::deserialize_macro(bad).ok, "reject CRC32 mismatch");
    }
    // 8. Corrupted Zstd stream
    {
        auto bad = zst.bytes;
        bad[mw::kMwrHeaderSize + 1] ^= 0xFF;
        EXPECT(!mw::deserialize_macro(bad).ok, "reject corrupted zstd stream");
    }
    // 9. Invalid EventType with valid CRC32
    {
        auto bad = raw.bytes;
        bad[mw::kMwrHeaderSize + 8] = 250; // invalid EventType
        const uint32_t newCrc = mw::compute_crc32(bad.data() + mw::kMwrHeaderSize, bad.size() - mw::kMwrHeaderSize);
        bad[24] = static_cast<uint8_t>(newCrc & 0xFFu);
        bad[25] = static_cast<uint8_t>((newCrc >> 8) & 0xFFu);
        bad[26] = static_cast<uint8_t>((newCrc >> 16) & 0xFFu);
        bad[27] = static_cast<uint8_t>((newCrc >> 24) & 0xFFu);
        EXPECT(!mw::deserialize_macro(bad).ok, "reject invalid EventType even with valid CRC");
    }
}

void test_settings_defaults_and_persistence() {
    mw::AppSettings def;
    EXPECT(def.record_hotkey.vk == mw::kVkF8 && def.record_hotkey.modifiers == 0, "default record hotkey F8");
    EXPECT(def.play_hotkey.vk == mw::kVkF9 && def.play_hotkey.modifiers == 0, "default play hotkey F9");
    EXPECT(def.playback_amount == 10, "default playback amount 10");
    EXPECT(def.infinite_playback == false, "default infinite playback OFF");
    EXPECT(def.precision_mode == false, "default precision mode OFF");
    EXPECT(def.lossless_compress == false, "default lossless compression OFF");
    EXPECT(def.dark_theme == false, "default dark theme OFF");
    EXPECT(def.always_on_top == false, "default always on top OFF");
    EXPECT(def.record_mouse_movement == true, "default record mouse movement ON");
    EXPECT(def.minimize_on_playback == false, "default minimize on playback OFF");
    EXPECT(def.is_playback_amount_active() == true, "playback amount active when infinite OFF");

    mw::AppSettings custom;
    custom.record_hotkey     = { 'R', mw::kModCtrl | mw::kModShift };
    custom.play_hotkey       = { 0x79, mw::kModAlt }; // Alt+F10
    custom.playback_amount   = 250;
    custom.infinite_playback = true;
    custom.precision_mode    = true;
    custom.lossless_compress = true;
    custom.dark_theme        = true;
    custom.always_on_top     = true;
    custom.record_mouse_movement = false;
    custom.minimize_on_playback = true;

    EXPECT(custom.is_playback_amount_active() == false, "playback amount disabled when infinite ON");

    const std::string ini = mw::serialize_settings_ini(custom);
    const mw::AppSettings loaded = mw::deserialize_settings_ini(ini);
    EXPECT(loaded == custom, "settings INI exact round-trip");
}

void test_settings_validation_and_recovery() {
    // Clamping & conflict resolution
    const std::string nastyIni =
        "[Hotkeys]\n"
        "RecordHotkey=F6\n"
        "PlayHotkey=F6\n"
        "[Playback]\n"
        "PlaybackAmount=9999999\n"
        "InfinitePlayback=yes\n"
        "[Engine]\n"
        "PrecisionMode=1\n"
        "LosslessCompression=invalid_bool\n"
        "[Appearance]\n"
        "DarkTheme=ON\n";

    const mw::AppSettings s = mw::deserialize_settings_ini(nastyIni);
    EXPECT(s.record_hotkey != s.play_hotkey, "conflicting hotkeys auto-resolved");
    EXPECT(s.playback_amount == mw::kMaxPlaybackAmount, "playback amount clamped to max");
    EXPECT(s.infinite_playback == true, "parses 'yes' as true");
    EXPECT(s.precision_mode == true, "parses '1' as true");
    EXPECT(s.lossless_compress == false, "invalid bool falls back to default");
    EXPECT(s.dark_theme == true, "parses 'ON' as true");

    // Negative / zero clamping
    const mw::AppSettings s2 = mw::deserialize_settings_ini("PlaybackAmount=-42\n");
    EXPECT(s2.playback_amount == mw::kMinPlaybackAmount, "negative playback amount clamped to 1");

    // Garbage INI recovery
    const mw::AppSettings s3 = mw::deserialize_settings_ini("%%%garbage%%%\n===\nPlaybackAmount=abc\nRecordHotkey=INVALID\n");
    EXPECT(s3 == mw::AppSettings{}, "corrupted INI recovers cleanly to defaults");

    // Hotkey formatting / parsing edge cases
    mw::HotkeyBinding hk{};
    EXPECT(mw::parse_hotkey("Ctrl+Alt+Shift+F12", hk), "parse multi-mod hotkey");
    EXPECT(mw::format_hotkey(hk) == "Ctrl+Alt+Shift+F12", "format multi-mod hotkey");
    EXPECT(mw::parse_hotkey("Insert", hk) && hk.vk == 0x2D, "parse Insert");
    EXPECT(!mw::parse_hotkey("NotAKey", hk), "reject unknown key name");
}

void test_behavior_settings() {
    const mw::AppSettings parsed = mw::deserialize_settings_ini(
        "[Behavior]\n"
        "always_on_top=true\n"
        "record_mouse_movement=off\n"
        "minimize_on_playback=yes\n"
    );
    EXPECT(parsed.always_on_top == true, "parse always_on_top true");
    EXPECT(parsed.record_mouse_movement == false, "parse record_mouse_movement off");
    EXPECT(parsed.minimize_on_playback == true, "parse minimize_on_playback yes");

    const std::string ini = mw::serialize_settings_ini(parsed);
    EXPECT(ini.find("always_on_top=true") != std::string::npos, "serialize always_on_top");
    EXPECT(ini.find("record_mouse_movement=false") != std::string::npos, "serialize record_mouse_movement");
    EXPECT(ini.find("minimize_on_playback=true") != std::string::npos, "serialize minimize_on_playback");
    EXPECT(mw::deserialize_settings_ini(ini) == parsed, "behavior settings round-trip");

    const mw::AppSettings bad = mw::deserialize_settings_ini(
        "always_on_top=maybe\nrecord_mouse_movement=nope\nminimize_on_playback=???\n"
    );
    EXPECT(bad.always_on_top == false, "invalid always_on_top keeps default OFF");
    EXPECT(bad.record_mouse_movement == true, "invalid record_mouse_movement keeps default ON");
    EXPECT(bad.minimize_on_playback == false, "invalid minimize_on_playback keeps default OFF");
}

} // namespace

void test_data_folder_pointer() {
    EXPECT(mw::trim_data_dir_pointer("  C:\\Users\\Vito\\Desktop\\MacroWorks\r\n") == "C:\\Users\\Vito\\Desktop\\MacroWorks",
           "pointer trims whitespace and keeps the first line");
    EXPECT(mw::data_dir_pointer_is_usable("C:\\Users\\Vito\\Desktop\\MacroWorks"),
           "drive path is usable");
    EXPECT(mw::data_dir_pointer_is_usable("D:/MacroWorks"),
           "forward-slash drive path is usable");
    EXPECT(mw::data_dir_pointer_is_usable("\\\\server\\share\\MacroWorks"),
           "UNC path is usable");
    EXPECT(!mw::data_dir_pointer_is_usable(""), "empty pointer is rejected");
    EXPECT(!mw::data_dir_pointer_is_usable("MacroWorks"), "relative pointer is rejected");
    EXPECT(!mw::data_dir_pointer_is_usable("C:MacroWorks"), "drive-relative pointer is rejected");
    std::string bom = "\xEF\xBB\xBF";
    bom += "C:\\Data\\MacroWorks\nignored";
    EXPECT(mw::trim_data_dir_pointer(bom) == "C:\\Data\\MacroWorks", "UTF-8 BOM and later lines are ignored");
    EXPECT(mw::data_dir_pointer_is_usable(bom), "BOM-prefixed absolute path is usable");
}

void test_settings_persistence_roundtrip_all_fields() {
    mw::AppSettings s;
    s.playback_amount = 42;
    s.infinite_playback = true;
    s.always_on_top = true;
    s.record_mouse_movement = false;
    s.minimize_on_playback = true;
    s.precision_mode = true;
    s.lossless_compress = true;
    s.dark_theme = true;
    const mw::AppSettings loaded = mw::deserialize_settings_ini(mw::serialize_settings_ini(s));
    EXPECT(loaded.playback_amount == 42, "playback amount persists");
    EXPECT(loaded.infinite_playback, "infinite playback persists");
    EXPECT(loaded.always_on_top, "always on top persists");
    EXPECT(!loaded.record_mouse_movement, "record mouse movement persists");
    EXPECT(loaded.minimize_on_playback, "minimize on playback persists");
    EXPECT(loaded.precision_mode, "precision mode persists");
    EXPECT(loaded.lossless_compress, "lossless compression persists");
    EXPECT(loaded.dark_theme, "dark theme persists");
}

int main() {
    std::cout << "Running MacroWorks unit test suite...\n";
    test_all_event_types_roundtrip();
    test_empty_recording_roundtrip();
    test_large_macro_compression_and_speed();
    test_corrupted_file_rejection();
    test_settings_defaults_and_persistence();
    test_behavior_settings();
    test_settings_validation_and_recovery();
    test_data_folder_pointer();
    test_settings_persistence_roundtrip_all_fields();

    std::cout << "Results: " << g_passed << " passed, " << g_failed << " failed.\n";
    return g_failed == 0 ? 0 : 1;
}

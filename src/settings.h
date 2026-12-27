#pragma once

#include <cstdint>
#include <string>

namespace mw {

// Standard Win32 modifier bitmask values (compatible with RegisterHotKey MOD_*)
constexpr uint32_t kModAlt   = 0x0001;
constexpr uint32_t kModCtrl  = 0x0002;
constexpr uint32_t kModShift = 0x0004;

// Standard Win32 virtual key codes for defaults
constexpr uint32_t kVkF8 = 0x77;
constexpr uint32_t kVkF9 = 0x78;

constexpr int kMinPlaybackAmount     = 1;
constexpr int kMaxPlaybackAmount     = 99999;
constexpr int kDefaultPlaybackAmount = 10;

struct HotkeyBinding {
    uint32_t vk        = 0;
    uint32_t modifiers = 0; // bitmask of kModAlt | kModCtrl | kModShift

    bool operator==(const HotkeyBinding& o) const noexcept {
        return vk == o.vk && modifiers == o.modifiers;
    }
    bool operator!=(const HotkeyBinding& o) const noexcept { return !(*this == o); }
};

struct AppSettings {
    HotkeyBinding record_hotkey     = { kVkF8, 0 };
    HotkeyBinding play_hotkey       = { kVkF9, 0 };
    int           playback_amount   = kDefaultPlaybackAmount;
    bool          infinite_playback = false;
    bool          precision_mode    = false;
    bool          lossless_compress = false;
    bool          dark_theme        = false;
    bool          always_on_top     = false;
    bool          record_mouse_movement = true;
    bool          minimize_on_playback  = false;

    bool is_playback_amount_active() const noexcept {
        return !infinite_playback;
    }

    bool operator==(const AppSettings& o) const noexcept {
        return record_hotkey == o.record_hotkey &&
               play_hotkey == o.play_hotkey &&
               playback_amount == o.playback_amount &&
               infinite_playback == o.infinite_playback &&
               precision_mode == o.precision_mode &&
               lossless_compress == o.lossless_compress &&
               dark_theme == o.dark_theme &&
               always_on_top == o.always_on_top &&
               record_mouse_movement == o.record_mouse_movement &&
               minimize_on_playback == o.minimize_on_playback;
    }
};

// Returns true if vk is an allowable main hotkey (F1-F12, A-Z, 0-9, Numpad, Insert/Home/End/PgUp/PgDn/Pause/ScrollLock)
bool is_valid_hotkey_vk(uint32_t vk) noexcept;

// Formats a hotkey binding for display & INI persistence, e.g. "F8", "Ctrl+Shift+R"
std::string format_hotkey(const HotkeyBinding& hk);

// Parses a hotkey string such as "F8" or "Ctrl+Alt+P". Returns false if invalid.
bool parse_hotkey(const std::string& text, HotkeyBinding& out);

// Clamps playback amount to [1, 99999].
int clamp_playback_amount(int value) noexcept;

// Validates and sanitizes an AppSettings struct (clamps values, prevents conflicting hotkeys).
void sanitize_settings(AppSettings& s);

// Pure INI serialization / deserialization (platform-independent for unit testing)
std::string serialize_settings_ini(const AppSettings& s);
AppSettings deserialize_settings_ini(const std::string& ini_content);

} // namespace mw

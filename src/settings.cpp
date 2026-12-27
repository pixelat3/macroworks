#include "settings.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

namespace mw {

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string to_upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool parse_bool(const std::string& val, bool fallback) {
    const std::string u = to_upper(trim(val));
    if (u == "1" || u == "TRUE" || u == "ON" || u == "YES") return true;
    if (u == "0" || u == "FALSE" || u == "OFF" || u == "NO") return false;
    return fallback;
}

std::string vk_to_name(uint32_t vk) {
    if (vk >= 0x70 && vk <= 0x7B) {
        return "F" + std::to_string(vk - 0x70 + 1);
    }
    if (vk >= 'A' && vk <= 'Z') {
        return std::string(1, static_cast<char>(vk));
    }
    if (vk >= '0' && vk <= '9') {
        return std::string(1, static_cast<char>(vk));
    }
    if (vk >= 0x60 && vk <= 0x69) {
        return "Num" + std::to_string(vk - 0x60);
    }
    switch (vk) {
        case 0x13: return "Pause";
        case 0x21: return "PageUp";
        case 0x22: return "PageDown";
        case 0x23: return "End";
        case 0x24: return "Home";
        case 0x2D: return "Insert";
        case 0x2E: return "Delete";
        case 0x91: return "ScrollLock";
        case 0x6A: return "NumMul";
        case 0x6B: return "NumAdd";
        case 0x6D: return "NumSub";
        case 0x6E: return "NumDec";
        case 0x6F: return "NumDiv";
        default:   return "";
    }
}

uint32_t name_to_vk(const std::string& raw) {
    const std::string u = to_upper(trim(raw));
    if (u.empty()) return 0;

    if (u.size() == 1) {
        char c = u[0];
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            return static_cast<uint32_t>(c);
        }
    }
    if (u[0] == 'F' && u.size() >= 2 && u.size() <= 3) {
        bool all_digits = true;
        for (size_t i = 1; i < u.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(u[i]))) all_digits = false;
        }
        if (all_digits) {
            int n = std::stoi(u.substr(1));
            if (n >= 1 && n <= 12) return static_cast<uint32_t>(0x70 + n - 1);
        }
    }
    if (u.rfind("NUM", 0) == 0 && u.size() == 4 && std::isdigit(static_cast<unsigned char>(u[3]))) {
        return static_cast<uint32_t>(0x60 + (u[3] - '0'));
    }
    if (u == "PAUSE") return 0x13;
    if (u == "PAGEUP" || u == "PGUP") return 0x21;
    if (u == "PAGEDOWN" || u == "PGDN") return 0x22;
    if (u == "END") return 0x23;
    if (u == "HOME") return 0x24;
    if (u == "INSERT" || u == "INS") return 0x2D;
    if (u == "DELETE" || u == "DEL") return 0x2E;
    if (u == "SCROLLLOCK") return 0x91;
    if (u == "NUMMUL") return 0x6A;
    if (u == "NUMADD") return 0x6B;
    if (u == "NUMSUB") return 0x6D;
    if (u == "NUMDEC") return 0x6E;
    if (u == "NUMDIV") return 0x6F;
    return 0;
}

} // namespace

bool is_valid_hotkey_vk(uint32_t vk) noexcept {
    if (vk >= 0x70 && vk <= 0x7B) return true; // F1-F12
    if (vk >= 'A' && vk <= 'Z') return true;
    if (vk >= '0' && vk <= '9') return true;
    if (vk >= 0x60 && vk <= 0x69) return true; // Numpad 0-9
    switch (vk) {
        case 0x13: // VK_PAUSE
        case 0x21: // VK_PRIOR (PageUp)
        case 0x22: // VK_NEXT (PageDown)
        case 0x23: // VK_END
        case 0x24: // VK_HOME
        case 0x2D: // VK_INSERT
        case 0x2E: // VK_DELETE
        case 0x91: // VK_SCROLL
        case 0x6A:
        case 0x6B:
        case 0x6D:
        case 0x6E:
        case 0x6F:
            return true;
        default:
            return false;
    }
}

std::string format_hotkey(const HotkeyBinding& hk) {
    const std::string key = vk_to_name(hk.vk);
    if (key.empty()) return "None";
    std::string out;
    if (hk.modifiers & kModCtrl)  out += "Ctrl+";
    if (hk.modifiers & kModAlt)   out += "Alt+";
    if (hk.modifiers & kModShift) out += "Shift+";
    out += key;
    return out;
}

bool parse_hotkey(const std::string& text, HotkeyBinding& out) {
    const std::string cleaned = trim(text);
    if (cleaned.empty()) return false;

    std::vector<std::string> parts;
    std::stringstream ss(cleaned);
    std::string item;
    while (std::getline(ss, item, '+')) {
        std::string t = trim(item);
        if (!t.empty()) parts.push_back(t);
    }
    if (parts.empty()) return false;

    uint32_t mods = 0;
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        const std::string u = to_upper(parts[i]);
        if (u == "CTRL" || u == "CONTROL") {
            mods |= kModCtrl;
        } else if (u == "ALT") {
            mods |= kModAlt;
        } else if (u == "SHIFT") {
            mods |= kModShift;
        } else {
            return false;
        }
    }

    const uint32_t vk = name_to_vk(parts.back());
    if (!is_valid_hotkey_vk(vk)) return false;

    out.vk = vk;
    out.modifiers = mods;
    return true;
}

int clamp_playback_amount(int value) noexcept {
    if (value < kMinPlaybackAmount) return kMinPlaybackAmount;
    if (value > kMaxPlaybackAmount) return kMaxPlaybackAmount;
    return value;
}

void sanitize_settings(AppSettings& s) {
    if (!is_valid_hotkey_vk(s.record_hotkey.vk)) {
        s.record_hotkey = { kVkF8, 0 };
    }
    s.record_hotkey.modifiers &= (kModAlt | kModCtrl | kModShift);

    if (!is_valid_hotkey_vk(s.play_hotkey.vk)) {
        s.play_hotkey = { kVkF9, 0 };
    }
    s.play_hotkey.modifiers &= (kModAlt | kModCtrl | kModShift);

    // Never allow identical hotkeys for Record and Play
    if (s.record_hotkey == s.play_hotkey) {
        if (s.record_hotkey.vk == kVkF9 && s.record_hotkey.modifiers == 0) {
            s.play_hotkey = { kVkF8, 0 };
        } else {
            s.play_hotkey = { kVkF9, 0 };
        }
    }

    s.playback_amount = clamp_playback_amount(s.playback_amount);
}

std::string serialize_settings_ini(const AppSettings& s) {
    std::ostringstream oss;
    oss << "; MacroWorks Configuration\n"
        << "[Hotkeys]\n"
        << "RecordHotkey=" << format_hotkey(s.record_hotkey) << "\n"
        << "PlayHotkey=" << format_hotkey(s.play_hotkey) << "\n"
        << "\n"
        << "[Playback]\n"
        << "PlaybackAmount=" << clamp_playback_amount(s.playback_amount) << "\n"
        << "InfinitePlayback=" << (s.infinite_playback ? "true" : "false") << "\n"
        << "\n"
        << "[Engine]\n"
        << "PrecisionMode=" << (s.precision_mode ? "true" : "false") << "\n"
        << "LosslessCompression=" << (s.lossless_compress ? "true" : "false") << "\n"
        << "\n"
        << "[Appearance]\n"
        << "DarkTheme=" << (s.dark_theme ? "true" : "false") << "\n"
        << "\n"
        << "[Behavior]\n"
        << "always_on_top=" << (s.always_on_top ? "true" : "false") << "\n"
        << "record_mouse_movement=" << (s.record_mouse_movement ? "true" : "false") << "\n"
        << "minimize_on_playback=" << (s.minimize_on_playback ? "true" : "false") << "\n";
    return oss.str();
}

AppSettings deserialize_settings_ini(const std::string& ini_content) {
    AppSettings s;
    std::istringstream iss(ini_content);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = trim(line);
        if (t.empty() || t[0] == ';' || t[0] == '#' || t[0] == '[') continue;
        const size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = to_upper(trim(t.substr(0, eq)));
        const std::string val = trim(t.substr(eq + 1));

        if (key == "RECORDHOTKEY") {
            HotkeyBinding hk;
            if (parse_hotkey(val, hk)) s.record_hotkey = hk;
        } else if (key == "PLAYHOTKEY") {
            HotkeyBinding hk;
            if (parse_hotkey(val, hk)) s.play_hotkey = hk;
        } else if (key == "PLAYBACKAMOUNT") {
            try {
                size_t pos = 0;
                long long parsed = std::stoll(val, &pos);
                if (pos == val.size()) {
                    if (parsed < kMinPlaybackAmount) s.playback_amount = kMinPlaybackAmount;
                    else if (parsed > kMaxPlaybackAmount) s.playback_amount = kMaxPlaybackAmount;
                    else s.playback_amount = static_cast<int>(parsed);
                }
            } catch (...) {
                // Keep default on invalid numeric value
            }
        } else if (key == "INFINITEPLAYBACK") {
            s.infinite_playback = parse_bool(val, s.infinite_playback);
        } else if (key == "PRECISIONMODE") {
            s.precision_mode = parse_bool(val, s.precision_mode);
        } else if (key == "LOSSLESSCOMPRESSION") {
            s.lossless_compress = parse_bool(val, s.lossless_compress);
        } else if (key == "DARKTHEME") {
            s.dark_theme = parse_bool(val, s.dark_theme);
        } else if (key == "ALWAYS_ON_TOP" || key == "ALWAYSONTOP") {
            s.always_on_top = parse_bool(val, s.always_on_top);
        } else if (key == "RECORD_MOUSE_MOVEMENT" || key == "RECORDMOUSEMOVEMENT") {
            s.record_mouse_movement = parse_bool(val, s.record_mouse_movement);
        } else if (key == "MINIMIZE_ON_PLAYBACK" || key == "MINIMIZEONPLAYBACK") {
            s.minimize_on_playback = parse_bool(val, s.minimize_on_playback);
        }
    }
    sanitize_settings(s);
    return s;
}

} // namespace mw

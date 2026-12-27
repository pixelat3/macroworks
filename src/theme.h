#pragma once

#include <cstdint>

#include <d2d1.h>
#include <dwmapi.h>
#include <windows.h>

namespace mw {

struct ThemePalette {
    D2D1_COLOR_F windowBg;
    D2D1_COLOR_F cardBg;
    D2D1_COLOR_F cardBorder;

    D2D1_COLOR_F btnBg;
    D2D1_COLOR_F btnBorder;
    D2D1_COLOR_F btnBorderHover;
    D2D1_COLOR_F btnBorderPress;
    D2D1_COLOR_F btnText;
    D2D1_COLOR_F btnIcon;
    D2D1_COLOR_F btnDisabledText;
    D2D1_COLOR_F btnDisabledBorder;

    D2D1_COLOR_F textPrimary;
    D2D1_COLOR_F textSecondary;
    D2D1_COLOR_F textMuted;
    D2D1_COLOR_F divider;

    D2D1_COLOR_F accent;
    D2D1_COLOR_F recordRed;
    D2D1_COLOR_F playGreen;
    D2D1_COLOR_F precisionPink;
    D2D1_COLOR_F heartRed;
    D2D1_COLOR_F warnAmber;

    D2D1_COLOR_F toggleOffTrack;
    D2D1_COLOR_F toggleOffBorder;
    D2D1_COLOR_F toggleOnTrack;
    D2D1_COLOR_F toggleThumb;

    D2D1_COLOR_F inputBg;
    D2D1_COLOR_F inputBorder;
    D2D1_COLOR_F inputBorderFocus;
};

inline D2D1_COLOR_F rgb(uint8_t r, uint8_t g, uint8_t b, float a = 1.0f) noexcept {
    return D2D1::ColorF(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

inline D2D1_COLOR_F lerp_color(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t) noexcept {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    return D2D1::ColorF(
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        a.a + (b.a - a.a) * t
    );
}

inline ThemePalette get_theme(bool dark) noexcept {
    if (!dark) {
        // Cohesive Light Theme (crisp Windows 11-inspired neutral slate)
        return ThemePalette{
            /* windowBg          */ rgb(246, 247, 249),
            /* cardBg            */ rgb(255, 255, 255),
            /* cardBorder        */ rgb(226, 230, 236),

            /* btnBg             */ rgb(255, 255, 255),
            /* btnBorder         */ rgb(218, 223, 231),
            /* btnBorderHover    */ rgb(99, 102, 241),   // Indigo 500
            /* btnBorderPress    */ rgb(67, 56, 202),    // Indigo 700
            /* btnText           */ rgb(24, 28, 36),
            /* btnIcon           */ rgb(51, 60, 77),
            /* btnDisabledText   */ rgb(160, 168, 180),
            /* btnDisabledBorder */ rgb(232, 235, 240),

            /* textPrimary       */ rgb(20, 24, 31),
            /* textSecondary     */ rgb(86, 95, 112),
            /* textMuted         */ rgb(134, 143, 158),
            /* divider           */ rgb(228, 232, 238),

            /* accent            */ rgb(79, 70, 229),    // Indigo 600
            /* recordRed         */ rgb(225, 29, 72),    // Rose 600
            /* playGreen         */ rgb(16, 156, 102),   // Emerald 600
            /* precisionPink     */ rgb(219, 39, 119),   // Pink 600
            /* heartRed          */ rgb(239, 68, 68),    // Red 500
            /* warnAmber         */ rgb(217, 119, 6),    // Amber 600

            /* toggleOffTrack    */ rgb(226, 230, 236),
            /* toggleOffBorder   */ rgb(203, 210, 220),
            /* toggleOnTrack     */ rgb(79, 70, 229),
            /* toggleThumb       */ rgb(255, 255, 255),

            /* inputBg           */ rgb(248, 249, 251),
            /* inputBorder       */ rgb(210, 216, 226),
            /* inputBorderFocus  */ rgb(79, 70, 229)
        };
    }

    // Cohesive Dark Theme (deep graphite-slate, high contrast, soft borders)
    return ThemePalette{
        /* windowBg          */ rgb(20, 22, 27),
        /* cardBg            */ rgb(28, 31, 38),
        /* cardBorder        */ rgb(46, 51, 62),

        /* btnBg             */ rgb(28, 31, 38),
        /* btnBorder         */ rgb(52, 58, 70),
        /* btnBorderHover    */ rgb(129, 140, 248),  // Indigo 400
        /* btnBorderPress    */ rgb(165, 180, 252),  // Indigo 300
        /* btnText           */ rgb(238, 241, 247),
        /* btnIcon           */ rgb(203, 211, 224),
        /* btnDisabledText   */ rgb(94, 102, 118),
        /* btnDisabledBorder */ rgb(38, 42, 52),

        /* textPrimary       */ rgb(240, 243, 248),
        /* textSecondary     */ rgb(156, 165, 180),
        /* textMuted         */ rgb(108, 117, 132),
        /* divider           */ rgb(42, 46, 56),

        /* accent            */ rgb(129, 140, 248),  // Indigo 400
        /* recordRed         */ rgb(251, 113, 133),  // Rose 400
        /* playGreen         */ rgb(52, 211, 153),   // Emerald 400
        /* precisionPink     */ rgb(244, 114, 182),  // Pink 400
        /* heartRed          */ rgb(248, 113, 113),  // Red 400
        /* warnAmber         */ rgb(251, 191, 36),   // Amber 400

        /* toggleOffTrack    */ rgb(44, 49, 60),
        /* toggleOffBorder   */ rgb(62, 69, 84),
        /* toggleOnTrack     */ rgb(99, 102, 241),
        /* toggleThumb       */ rgb(244, 246, 250),

        /* inputBg           */ rgb(22, 25, 31),
        /* inputBorder       */ rgb(56, 63, 76),
        /* inputBorderFocus  */ rgb(129, 140, 248)
    };
}

// Syncs native Windows 10/11 titlebar to dark/light mode immediately
inline void apply_dwm_dark_titlebar(HWND hwnd, bool dark) noexcept {
    if (!hwnd) return;
    const BOOL value = dark ? TRUE : FALSE;
    // DWMWA_USE_IMMERSIVE_DARK_MODE = 20 (Win10 20H1+ & Win11), 19 (Win10 1903/1909)
    constexpr DWORD kDwmwaImmersiveDarkMode = 20;
    constexpr DWORD kDwmwaImmersiveDarkModeLegacy = 19;
    if (FAILED(DwmSetWindowAttribute(hwnd, kDwmwaImmersiveDarkMode, &value, sizeof(value)))) {
        DwmSetWindowAttribute(hwnd, kDwmwaImmersiveDarkModeLegacy, &value, sizeof(value));
    }
    // Hint Windows 11 caption color to match window background seamlessly
    constexpr DWORD kDwmwaCaptionColor = 35;
    const COLORREF caption = dark ? RGB(20, 22, 27) : RGB(246, 247, 249);
    DwmSetWindowAttribute(hwnd, kDwmwaCaptionColor, &caption, sizeof(caption));
}

} // namespace mw

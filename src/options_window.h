#pragma once

#include "chrome.h"
#include "settings.h"
#include "theme.h"

#include <d2d1.h>
#include <dwrite.h>
#include <functional>
#include <string>
#include <windows.h>

namespace mw {

class OptionsWindow {
public:
    struct Callbacks {
        std::function<void(const AppSettings&)> on_settings_changed;
        std::function<void(bool capturing)>     on_hotkey_capture_state;
        std::function<std::string(const AppSettings&)> on_rebind_hotkeys;
        std::function<void(bool dialog_open)> on_modal_dialog;
    };

    OptionsWindow(ID2D1Factory* d2d_factory, IDWriteFactory* dwrite_factory);
    ~OptionsWindow();

    OptionsWindow(const OptionsWindow&) = delete;
    OptionsWindow& operator=(const OptionsWindow&) = delete;

    void show(HWND owner, const AppSettings& current_settings, Callbacks callbacks);
    void close();
    bool is_open() const noexcept { return hwnd_ != nullptr && IsWindow(hwnd_); }
    HWND hwnd() const noexcept { return hwnd_; }

    void sync_settings(const AppSettings& settings);

private:
    static constexpr float kLogicalW = 340.0f;
    static constexpr float kLogicalH = 620.0f;
    static constexpr UINT_PTR kAnimTimerId  = 1;
    static constexpr UINT_PTR kCaretTimerId = 2;
    static constexpr UINT_PTR kTipTimerId   = 3;

    enum class HitId {
        None,
        RecHotkeyBtn,
        PlayHotkeyBtn,
        AmountBox,
        AmountMinus,
        AmountPlus,
        ToggleInfinite,
        TogglePrecision,
        ToggleCompression,
        ToggleDarkTheme,
        ToggleAlwaysOnTop,
        ToggleRecordMouse,
        ToggleMinimizePlayback,
        VersionLink,
        ChangeDataFolder
    };

    enum class InfoId {
        None,
        RecHotkey,
        PlayHotkey,
        Amount,
        Infinite,
        Precision,
        Compression,
        DarkTheme,
        AlwaysOnTop,
        RecordMouse,
        MinimizePlayback
    };

    struct Layout {
        D2D1_RECT_F cardHotkeys{};
        D2D1_RECT_F recHotkeyBtn{};
        D2D1_RECT_F playHotkeyBtn{};
        D2D1_RECT_F recLabel{};
        D2D1_RECT_F playLabel{};

        D2D1_RECT_F cardPlayback{};
        D2D1_RECT_F amountMinusBtn{};
        D2D1_RECT_F amountBox{};
        D2D1_RECT_F amountPlusBtn{};
        D2D1_RECT_F toggleInfinite{};
        D2D1_RECT_F amountLabel{};
        D2D1_RECT_F infiniteLabel{};

        D2D1_RECT_F cardEngine{};
        D2D1_RECT_F togglePrecision{};
        D2D1_RECT_F toggleCompression{};
        D2D1_RECT_F precisionLabel{};
        D2D1_RECT_F compressionLabel{};

        D2D1_RECT_F cardBehavior{};
        D2D1_RECT_F toggleAlwaysOnTop{};
        D2D1_RECT_F toggleRecordMouse{};
        D2D1_RECT_F toggleMinimizePlayback{};
        D2D1_RECT_F alwaysOnTopLabel{};
        D2D1_RECT_F recordMouseLabel{};
        D2D1_RECT_F minimizePlaybackLabel{};

        D2D1_RECT_F cardAppearance{};
        D2D1_RECT_F toggleDarkTheme{};
        D2D1_RECT_F darkLabel{};

        D2D1_RECT_F cardData{};
        D2D1_RECT_F dataLabel{};
        D2D1_RECT_F changeDataBtn{};
        D2D1_RECT_F versionBtn{};
    };

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handle_message(UINT msg, WPARAM wParam, LPARAM lParam);

    void create_device_resources();
    void discard_device_resources();
    void create_text_formats();
    void discard_text_formats();

    Layout compute_layout() const noexcept;
    HitId hit_test(float dipX, float dipY) const noexcept;
    InfoId hit_info(float dipX, float dipY) const noexcept;
    D2D1_RECT_F info_rect_for(InfoId id, const Layout& L) const;
    float label_width(const wchar_t* text) const;

    void render();
    void draw_card(const D2D1_RECT_F& r, const wchar_t* title, const ThemePalette& th);
    void draw_outline_button(const D2D1_RECT_F& r, const std::wstring& text,
                             bool hovered, bool pressed, bool active, bool disabled,
                             const ThemePalette& th, float radius = 7.0f);
    void draw_toggle(const D2D1_RECT_F& r, float anim_t, bool hovered, const ThemePalette& th);
    void draw_label_with_info(const D2D1_RECT_F& labelRc, const wchar_t* text, InfoId id,
                              bool disabled, const ThemePalette& th);
    void draw_info_icon(const D2D1_RECT_F& r, bool hovered, const ThemePalette& th);
    void draw_tooltip(const ThemePalette& th);

    void on_click(HitId id);
    void begin_hotkey_capture(bool is_record);
    void cancel_hotkey_capture();
    bool handle_hotkey_keydown(WPARAM vk);
    void commit_amount_text();
    void step_amount(int delta);
    void notify_changed();
    void start_anim_timer();
    void update_dpi(UINT new_dpi);
    void set_info_hover(InfoId id);
    void choose_data_folder();

    ID2D1Factory*          d2d_factory_ = nullptr;
    IDWriteFactory*        dwrite_factory_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    ID2D1SolidColorBrush*  brush_ = nullptr;

    IDWriteTextFormat*     fmt_title_   = nullptr;
    IDWriteTextFormat*     fmt_section_ = nullptr;
    IDWriteTextFormat*     fmt_label_   = nullptr;
    IDWriteTextFormat*     fmt_btn_     = nullptr;
    IDWriteTextFormat*     fmt_notice_  = nullptr;
    IDWriteTextFormat*     fmt_info_    = nullptr;
    IDWriteTextFormat*     fmt_tip_     = nullptr;

    HWND         hwnd_ = nullptr;
    UINT         dpi_ = 96;
    AppSettings  settings_{};
    Callbacks    callbacks_{};

    HitId        hover_id_ = HitId::None;
    HitId        press_id_ = HitId::None;
    bool         tracking_mouse_ = false;

    CaptionBtn   hover_caption_ = CaptionBtn::None;
    CaptionBtn   press_caption_ = CaptionBtn::None;

    InfoId       hover_info_ = InfoId::None;
    InfoId       tip_id_ = InfoId::None;
    float        tip_alpha_ = 0.0f;
    bool         tip_timer_running_ = false;

    int          capturing_hotkey_ = 0;
    std::wstring notice_text_;
    bool         notice_is_error_ = false;

    bool         amount_focused_ = false;
    bool         caret_visible_ = true;
    std::wstring amount_text_ = L"10";

    float        anim_infinite_ = 0.0f;
    float        anim_precision_ = 0.0f;
    float        anim_compression_ = 0.0f;
    float        anim_dark_ = 0.0f;
    float        anim_always_on_top_ = 0.0f;
    float        anim_record_mouse_ = 1.0f;
    float        anim_minimize_playback_ = 0.0f;
    bool         hover_version_ = false;
    bool         hover_data_tip_ = false;
    bool         press_version_ = false;
    bool         anim_timer_running_ = false;
};

} // namespace mw

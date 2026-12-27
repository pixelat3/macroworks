#pragma once

#include "chrome.h"
#include "macro_format.h"
#include "options_window.h"
#include "player.h"
#include "recorder.h"
#include "settings.h"
#include "theme.h"

#include <d2d1.h>
#include <dwrite.h>
#include <memory>
#include <string>
#include <windows.h>

namespace mw {

class MainWindow {
public:
    MainWindow(ID2D1Factory* d2d_factory, IDWriteFactory* dwrite_factory);
    ~MainWindow();

    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool create(HINSTANCE hInst, int nCmdShow);
    HWND hwnd() const noexcept { return hwnd_; }

private:
    static constexpr float kLogicalW = 548.0f;
    static constexpr float kLogicalH = 176.0f;

    static constexpr int kHotkeyRecordId = 1;
    static constexpr int kHotkeyPlayId   = 2;

    static constexpr UINT_PTR kAnimTimerId = 10;

    static constexpr UINT kMsgRecCount     = WM_APP + 1;
    static constexpr UINT kMsgPlayProgress = WM_APP + 2;

    enum ButtonIdx {
        BtnRecord  = 0,
        BtnPlay    = 1,
        BtnImport  = 2,
        BtnExport  = 3,
        BtnOptions = 4,
        BtnCount   = 5
    };

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handle_message(UINT msg, WPARAM wParam, LPARAM lParam);

    void create_device_resources();
    void discard_device_resources();
    void create_text_formats();
    void discard_text_formats();

    D2D1_RECT_F button_rect(int idx) const noexcept;
    int hit_test_button(float x, float y) const noexcept;
    bool is_button_enabled(int idx) const noexcept;

    void render();
    void draw_button(int idx, const ThemePalette& th);
    void draw_button_icon(int idx, float cx, float cy, const D2D1_COLOR_F& color, const ThemePalette& th);
    void draw_heart(float cx, float cy, float size, const D2D1_COLOR_F& color);

    void on_button_click(int idx);
    void toggle_record();
    void toggle_play();
    void do_import();
    void do_export();
    void open_options();

    std::string register_hotkeys(const AppSettings& s);
    void unregister_hotkeys();
    void apply_settings(const AppSettings& next);
    void apply_always_on_top();
    void suspend_topmost_for_dialog(bool dialog_open);
    void apply_behavior_settings();
    void minimize_for_playback();
    void restore_after_playback();
    void show_error(const std::wstring& text);
    void start_anim_timer();
    void update_dpi(UINT new_dpi);

    ID2D1Factory*          d2d_factory_    = nullptr;
    IDWriteFactory*        dwrite_factory_ = nullptr;
    ID2D1HwndRenderTarget* rt_             = nullptr;
    ID2D1SolidColorBrush*  brush_          = nullptr;
    ID2D1StrokeStyle*      round_stroke_   = nullptr;

    IDWriteTextFormat*     fmt_title_      = nullptr;
    IDWriteTextFormat*     fmt_hint_       = nullptr;
    IDWriteTextFormat*     fmt_btn_        = nullptr;
    IDWriteTextFormat*     fmt_footer_     = nullptr;
    IDWriteTextFormat*     fmt_precision_  = nullptr;

    HWND         hwnd_ = nullptr;
    UINT         dpi_ = 96;

    AppSettings  settings_{};
    MacroRecording recording_{};
    Recorder     recorder_{};
    Player       player_{};
    std::unique_ptr<OptionsWindow> options_wnd_;

    int          hover_btn_ = -1;
    int          press_btn_ = -1;
    bool         tracking_mouse_ = false;
    float        hover_anim_[BtnCount]{};
    bool         anim_timer_running_ = false;

    CaptionBtn   hover_caption_ = CaptionBtn::None;
    CaptionBtn   press_caption_ = CaptionBtn::None;

    bool         minimized_for_playback_ = false;
    bool         options_hidden_for_playback_ = false;
};

} // namespace mw

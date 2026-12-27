#include "options_window.h"
#include "data_folder.h"
#include "logger.h"
#include "version.h"
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <windowsx.h>

namespace mw {

namespace {

const wchar_t* kOptionsClassName = L"MacroWorksOptionsWndClass";

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

bool pt_in_rect(const D2D1_RECT_F& r, float x, float y) noexcept {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

bool step_towards(float& current, float target, float speed) noexcept {
    const float diff = target - current;
    if (std::fabs(diff) <= 0.01f) {
        current = target;
        return false;
    }
    current += diff * speed;
    return true;
}

const wchar_t* tooltip_for(int id) {
    switch (id) {
        case 1: return L"Starts or stops recording. Works globally, even when MacroWorks is minimized.";
        case 2: return L"Starts or stops playback. Works globally, even when MacroWorks is minimized.";
        case 3: return L"How many times the macro plays, from 1 to 99999. Disabled while Infinite Playback is on.";
        case 4: return L"Repeats the macro until you stop it. Playback Amount is ignored while this is on.";
        case 5: return L"Uses high-resolution timing so playback follows the recorded delays more closely.";
        case 6: return L"Compresses exported .mwr files with Zstandard without changing any recorded events.";
        case 7: return L"Switches the whole interface, including this window, between light and dark.";
        case 8: return L"Keeps MacroWorks above other windows.";
        case 9: return L"Records mouse movement. Turn this off to capture only clicks, scrolling, and keyboard input.";
        case 10: return L"Minimizes MacroWorks when playback starts, then restores it when playback finishes or stops.";
        default: return L"";
    }
}

} // namespace

OptionsWindow::OptionsWindow(ID2D1Factory* d2d_factory, IDWriteFactory* dwrite_factory)
    : d2d_factory_(d2d_factory), dwrite_factory_(dwrite_factory) {
    create_text_formats();
}

OptionsWindow::~OptionsWindow() {
    close();
    discard_text_formats();
}

void OptionsWindow::create_text_formats() {
    if (!dwrite_factory_) return;

    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        12.5f, L"en-us", &fmt_title_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        10.5f, L"en-us", &fmt_section_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        12.5f, L"en-us", &fmt_label_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        12.0f, L"en-us", &fmt_btn_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        10.5f, L"en-us", &fmt_notice_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        9.0f, L"en-us", &fmt_info_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        11.5f, L"en-us", &fmt_tip_
    );

    if (fmt_title_)   fmt_title_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (fmt_section_) fmt_section_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (fmt_label_)   fmt_label_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (fmt_btn_) {
        fmt_btn_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        fmt_btn_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    if (fmt_notice_) {
        fmt_notice_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        fmt_notice_->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }
    if (fmt_info_) {
        fmt_info_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        fmt_info_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    if (fmt_tip_) fmt_tip_->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
}

void OptionsWindow::discard_text_formats() {
    auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
    rel(fmt_title_);
    rel(fmt_section_);
    rel(fmt_label_);
    rel(fmt_btn_);
    rel(fmt_notice_);
    rel(fmt_info_);
    rel(fmt_tip_);
}

void OptionsWindow::create_device_resources() {
    if (rt_ || !hwnd_ || !d2d_factory_) return;

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const D2D1_SIZE_U size = D2D1::SizeU(
        static_cast<UINT32>(std::max<LONG>(1, rc.right - rc.left)),
        static_cast<UINT32>(std::max<LONG>(1, rc.bottom - rc.top))
    );

    D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties();
    rtProps.dpiX = static_cast<float>(dpi_);
    rtProps.dpiY = static_cast<float>(dpi_);

    if (SUCCEEDED(d2d_factory_->CreateHwndRenderTarget(
            rtProps, D2D1::HwndRenderTargetProperties(hwnd_, size), &rt_))) {
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        rt_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &brush_);
    }
}

void OptionsWindow::discard_device_resources() {
    if (brush_) { brush_->Release(); brush_ = nullptr; }
    if (rt_)    { rt_->Release();    rt_ = nullptr; }
}

void OptionsWindow::show(HWND owner, const AppSettings& current_settings, Callbacks callbacks) {
    settings_ = current_settings;
    callbacks_ = std::move(callbacks);
    amount_text_ = std::to_wstring(settings_.playback_amount);
    anim_infinite_    = settings_.infinite_playback ? 1.0f : 0.0f;
    anim_precision_   = settings_.precision_mode ? 1.0f : 0.0f;
    anim_compression_ = settings_.lossless_compress ? 1.0f : 0.0f;
    anim_dark_        = settings_.dark_theme ? 1.0f : 0.0f;
    anim_always_on_top_ = settings_.always_on_top ? 1.0f : 0.0f;
    anim_record_mouse_ = settings_.record_mouse_movement ? 1.0f : 0.0f;
    anim_minimize_playback_ = settings_.minimize_on_playback ? 1.0f : 0.0f;
    notice_text_.clear();
    notice_is_error_ = false;
    capturing_hotkey_ = 0;
    amount_focused_ = false;
    hover_info_ = InfoId::None;
    tip_alpha_ = 0.0f;
    hover_caption_ = CaptionBtn::None;
    press_caption_ = CaptionBtn::None;

    if (is_open()) {
        apply_custom_frame(hwnd_, settings_.dark_theme);
        SetForegroundWindow(hwnd_);
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = OptionsWindow::wnd_proc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hIconSm       = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.lpszClassName = kOptionsClassName;
    RegisterClassExW(&wc);

    dpi_ = owner ? GetDpiForWindow(owner) : 96;
    if (dpi_ == 0) dpi_ = 96;
    const float scale = static_cast<float>(dpi_) / 96.0f;

    int posX = CW_USEDEFAULT;
    int posY = CW_USEDEFAULT;
    const int winW = static_cast<int>(std::lround(kLogicalW * scale));
    const int winH = static_cast<int>(std::lround(kLogicalH * scale));

    if (owner) {
        RECT orc{};
        GetWindowRect(owner, &orc);
        posX = orc.left + ((orc.right - orc.left) - winW) / 2;
        posY = orc.top + ((orc.bottom - orc.top) - winH) / 2;
        if (posY < 20) posY = 20;
    }

    hwnd_ = CreateWindowExW(
        0, kOptionsClassName, L"Options",
        kCustomFrameStyle, posX, posY, winW, winH,
        owner, nullptr, hInst, this
    );

    if (hwnd_) {
        const UINT actualDpi = GetDpiForWindow(hwnd_);
        if (actualDpi) dpi_ = actualDpi;
        apply_custom_frame(hwnd_, settings_.dark_theme);
        size_client_to_logical(hwnd_, kLogicalW, kLogicalH, dpi_, false);
        if (owner) {
            RECT orc{};
            RECT wr{};
            GetWindowRect(owner, &orc);
            GetWindowRect(hwnd_, &wr);
            const int w = wr.right - wr.left;
            const int h = wr.bottom - wr.top;
            int x = orc.left + ((orc.right - orc.left) - w) / 2;
            int y = orc.top + ((orc.bottom - orc.top) - h) / 2;
            if (y < 20) y = 20;
            SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
    }
}

void OptionsWindow::close() {
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
}

void OptionsWindow::sync_settings(const AppSettings& settings) {
    settings_ = settings;
    if (!amount_focused_) {
        amount_text_ = std::to_wstring(settings_.playback_amount);
    }
    if (hwnd_) {
        apply_custom_frame(hwnd_, settings_.dark_theme);
        start_anim_timer();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void OptionsWindow::update_dpi(UINT new_dpi) {
    if (new_dpi == 0) return;
    dpi_ = new_dpi;
    if (rt_) {
        rt_->SetDpi(static_cast<float>(dpi_), static_cast<float>(dpi_));
    }
}

OptionsWindow::Layout OptionsWindow::compute_layout() const noexcept {
    Layout L{};
    const float pad = 12.0f;
    const float right = kLogicalW - pad;

    // Two-row sections use a 10 DIP gap between stacked controls.
    // Playback Amount controls are 26 DIP tall; the Infinite Playback toggle
    // starts 12 DIP below that box so it is not flush against it.
    L.cardHotkeys   = D2D1::RectF(pad, 46.0f, right, 136.0f);
    L.recLabel      = D2D1::RectF(pad + 12.0f, 68.0f, right - 118.0f, 94.0f);
    L.playLabel     = D2D1::RectF(pad + 12.0f, 104.0f, right - 118.0f, 130.0f);
    L.recHotkeyBtn  = D2D1::RectF(right - 108.0f, 68.0f, right - 10.0f, 94.0f);
    L.playHotkeyBtn = D2D1::RectF(right - 108.0f, 104.0f, right - 10.0f, 130.0f);

    L.cardPlayback   = D2D1::RectF(pad, 144.0f, right, 234.0f);
    L.amountLabel    = D2D1::RectF(pad + 12.0f, 166.0f, right - 122.0f, 192.0f);
    L.amountMinusBtn = D2D1::RectF(right - 112.0f, 166.0f, right - 86.0f, 192.0f);
    L.amountBox      = D2D1::RectF(right - 82.0f,  166.0f, right - 40.0f, 192.0f);
    L.amountPlusBtn  = D2D1::RectF(right - 36.0f,  166.0f, right - 10.0f, 192.0f);
    L.infiniteLabel  = D2D1::RectF(pad + 12.0f, 202.0f, right - 58.0f, 228.0f);
    L.toggleInfinite = D2D1::RectF(right - 48.0f, 204.0f, right - 10.0f, 226.0f);

    L.cardBehavior             = D2D1::RectF(pad, 242.0f, right, 360.0f);
    L.alwaysOnTopLabel         = D2D1::RectF(pad + 12.0f, 264.0f, right - 58.0f, 290.0f);
    L.toggleAlwaysOnTop        = D2D1::RectF(right - 48.0f, 266.0f, right - 10.0f, 288.0f);
    L.recordMouseLabel         = D2D1::RectF(pad + 12.0f, 296.0f, right - 58.0f, 322.0f);
    L.toggleRecordMouse        = D2D1::RectF(right - 48.0f, 298.0f, right - 10.0f, 320.0f);
    L.minimizePlaybackLabel    = D2D1::RectF(pad + 12.0f, 328.0f, right - 58.0f, 354.0f);
    L.toggleMinimizePlayback   = D2D1::RectF(right - 48.0f, 330.0f, right - 10.0f, 352.0f);

    L.cardEngine        = D2D1::RectF(pad, 368.0f, right, 452.0f);
    L.precisionLabel    = D2D1::RectF(pad + 12.0f, 390.0f, right - 58.0f, 416.0f);
    L.togglePrecision   = D2D1::RectF(right - 48.0f, 392.0f, right - 10.0f, 414.0f);
    L.compressionLabel  = D2D1::RectF(pad + 12.0f, 422.0f, right - 58.0f, 448.0f);
    L.toggleCompression = D2D1::RectF(right - 48.0f, 424.0f, right - 10.0f, 446.0f);

    L.cardAppearance  = D2D1::RectF(pad, 460.0f, right, 514.0f);
    L.darkLabel       = D2D1::RectF(pad + 12.0f, 482.0f, right - 58.0f, 508.0f);
    L.toggleDarkTheme = D2D1::RectF(right - 48.0f, 484.0f, right - 10.0f, 506.0f);

    // Unlabeled Data Folder card. 8 DIP below Appearance, matching the gaps between cards.
    L.cardData      = D2D1::RectF(pad, 522.0f, right, 568.0f);
    L.dataLabel     = D2D1::RectF(pad + 12.0f, 532.0f, right - 118.0f, 558.0f);
    L.changeDataBtn = D2D1::RectF(right - 108.0f, 532.0f, right - 10.0f, 558.0f);

    // 14 DIP from the Data Folder card to the version button, and 14 DIP below it.
    L.versionBtn = D2D1::RectF((kLogicalW - 148.0f) * 0.5f, 582.0f, (kLogicalW + 148.0f) * 0.5f, 606.0f);

    return L;
}

float OptionsWindow::label_width(const wchar_t* text) const {
    if (!dwrite_factory_ || !fmt_label_ || !text) return 0.0f;
    IDWriteTextLayout* layout = nullptr;
    float width = 0.0f;
    const UINT32 len = static_cast<UINT32>(wcslen(text));
    if (SUCCEEDED(dwrite_factory_->CreateTextLayout(text, len, fmt_label_, 240.0f, 28.0f, &layout))) {
        DWRITE_TEXT_METRICS tm{};
        layout->GetMetrics(&tm);
        width = tm.width;
        layout->Release();
    }
    return width;
}

D2D1_RECT_F OptionsWindow::info_rect_for(InfoId id, const Layout& L) const {
    const D2D1_RECT_F* label = nullptr;
    const wchar_t* text = L"";
    switch (id) {
        case InfoId::RecHotkey:   label = &L.recLabel; text = L"Recording Hotkey"; break;
        case InfoId::PlayHotkey:  label = &L.playLabel; text = L"Playback Hotkey"; break;
        case InfoId::Amount:      label = &L.amountLabel; text = L"Playback Amount"; break;
        case InfoId::Infinite:    label = &L.infiniteLabel; text = L"Infinite Playback"; break;
        case InfoId::Precision:   label = &L.precisionLabel; text = L"Precision Mode"; break;
        case InfoId::Compression: label = &L.compressionLabel; text = L"Lossless Compression"; break;
        case InfoId::DarkTheme:   label = &L.darkLabel; text = L"Dark Theme"; break;
        case InfoId::AlwaysOnTop: label = &L.alwaysOnTopLabel; text = L"Always on Top"; break;
        case InfoId::RecordMouse: label = &L.recordMouseLabel; text = L"Record Mouse Movement"; break;
        case InfoId::MinimizePlayback: label = &L.minimizePlaybackLabel; text = L"Minimize on Playback"; break;
        default: return D2D1::RectF(0, 0, 0, 0);
    }
    const float w = label_width(text);
    const float size = 14.0f;
    const float left = label->left + w + 6.0f;
    const float cy = (label->top + label->bottom) * 0.5f;
    return D2D1::RectF(left, cy - size * 0.5f, left + size, cy + size * 0.5f);
}

OptionsWindow::InfoId OptionsWindow::hit_info(float x, float y) const noexcept {
    const Layout L = compute_layout();
    const InfoId ids[] = {
        InfoId::Precision, InfoId::Compression,
        InfoId::RecordMouse, InfoId::MinimizePlayback
    };
    for (InfoId id : ids) {
        D2D1_RECT_F r = info_rect_for(id, L);
        r.left -= 2.0f; r.top -= 2.0f; r.right += 2.0f; r.bottom += 2.0f;
        if (pt_in_rect(r, x, y)) return id;
    }
    return InfoId::None;
}

OptionsWindow::HitId OptionsWindow::hit_test(float x, float y) const noexcept {
    const Layout L = compute_layout();
    if (pt_in_rect(L.recHotkeyBtn, x, y))  return HitId::RecHotkeyBtn;
    if (pt_in_rect(L.playHotkeyBtn, x, y)) return HitId::PlayHotkeyBtn;
    if (!settings_.infinite_playback) {
        if (pt_in_rect(L.amountMinusBtn, x, y)) return HitId::AmountMinus;
        if (pt_in_rect(L.amountBox, x, y))      return HitId::AmountBox;
        if (pt_in_rect(L.amountPlusBtn, x, y))  return HitId::AmountPlus;
    }
    if (pt_in_rect(L.toggleInfinite, x, y))    return HitId::ToggleInfinite;
    if (pt_in_rect(L.togglePrecision, x, y))   return HitId::TogglePrecision;
    if (pt_in_rect(L.toggleCompression, x, y)) return HitId::ToggleCompression;
    if (pt_in_rect(L.toggleDarkTheme, x, y))   return HitId::ToggleDarkTheme;
    if (pt_in_rect(L.toggleAlwaysOnTop, x, y)) return HitId::ToggleAlwaysOnTop;
    if (pt_in_rect(L.toggleRecordMouse, x, y)) return HitId::ToggleRecordMouse;
    if (pt_in_rect(L.toggleMinimizePlayback, x, y)) return HitId::ToggleMinimizePlayback;
    if (pt_in_rect(L.changeDataBtn, x, y)) return HitId::ChangeDataFolder;
    if (pt_in_rect(L.versionBtn, x, y)) return HitId::VersionLink;
    return HitId::None;
}

void OptionsWindow::draw_card(const D2D1_RECT_F& r, const wchar_t* title, const ThemePalette& th) {
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, 10.0f, 10.0f);
    brush_->SetColor(th.cardBg);
    rt_->FillRoundedRectangle(rr, brush_);
    brush_->SetColor(th.cardBorder);
    rt_->DrawRoundedRectangle(rr, brush_, 1.0f);

    brush_->SetColor(th.textMuted);
    const D2D1_RECT_F tr = D2D1::RectF(r.left + 12.0f, r.top + 4.0f, r.right - 12.0f, r.top + 22.0f);
    rt_->DrawTextW(title, static_cast<UINT32>(wcslen(title)), fmt_section_, tr, brush_);
}

void OptionsWindow::draw_outline_button(const D2D1_RECT_F& r, const std::wstring& text,
                                        bool hovered, bool pressed, bool active, bool disabled,
                                        const ThemePalette& th, float radius) {
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, radius, radius);
    brush_->SetColor(th.inputBg);
    rt_->FillRoundedRectangle(rr, brush_);

    D2D1_COLOR_F borderCol = th.btnBorder;
    float strokeW = 1.15f;
    if (disabled) {
        borderCol = th.btnDisabledBorder;
        strokeW = 1.0f;
    } else if (active) {
        borderCol = th.accent;
        strokeW = 1.85f;
    } else if (pressed) {
        borderCol = th.btnBorderPress;
        strokeW = 1.85f;
    } else if (hovered) {
        borderCol = th.btnBorderHover;
        strokeW = 1.6f;
    }

    brush_->SetColor(borderCol);
    rt_->DrawRoundedRectangle(rr, brush_, strokeW);

    brush_->SetColor(disabled ? th.btnDisabledText : (active ? th.accent : th.textPrimary));
    rt_->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), fmt_btn_, r, brush_);
}

void OptionsWindow::draw_toggle(const D2D1_RECT_F& r, float anim_t, bool hovered, const ThemePalette& th) {
    const float h = r.bottom - r.top;
    const float radius = h * 0.5f;
    const D2D1_ROUNDED_RECT track = D2D1::RoundedRect(r, radius, radius);

    brush_->SetColor(lerp_color(th.toggleOffTrack, th.toggleOnTrack, anim_t));
    rt_->FillRoundedRectangle(track, brush_);

    brush_->SetColor(hovered ? th.btnBorderHover : lerp_color(th.toggleOffBorder, th.toggleOnTrack, anim_t));
    rt_->DrawRoundedRectangle(track, brush_, hovered ? 1.5f : 1.0f);

    const float pad = 3.0f;
    const float thumbR = radius - pad;
    const float cx = (r.left + radius) + anim_t * ((r.right - radius) - (r.left + radius));
    const float cy = (r.top + r.bottom) * 0.5f;
    brush_->SetColor(th.toggleThumb);
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), thumbR, thumbR), brush_);
}

void OptionsWindow::draw_info_icon(const D2D1_RECT_F& r, bool hovered, const ThemePalette& th) {
    const float cx = (r.left + r.right) * 0.5f;
    const float cy = (r.top + r.bottom) * 0.5f;
    const float rad = (r.right - r.left) * 0.5f;
    brush_->SetColor(hovered ? th.accent : th.textMuted);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rad, rad), brush_, hovered ? 1.35f : 1.1f);
    rt_->DrawTextW(L"i", 1, fmt_info_, r, brush_);
}

void OptionsWindow::draw_label_with_info(const D2D1_RECT_F& labelRc, const wchar_t* text, InfoId id,
                                         bool disabled, const ThemePalette& th) {
    brush_->SetColor(disabled ? th.btnDisabledText : th.textPrimary);
    rt_->DrawTextW(text, static_cast<UINT32>(wcslen(text)), fmt_label_, labelRc, brush_);
    const Layout L = compute_layout();
    draw_info_icon(info_rect_for(id, L), hover_info_ == id, th);
}

void OptionsWindow::draw_tooltip(const ThemePalette& th) {
    if (tip_id_ == InfoId::None || tip_alpha_ <= 0.01f) return;

    const wchar_t* text = tooltip_for(static_cast<int>(tip_id_));
    if (!text || !text[0] || !dwrite_factory_ || !fmt_tip_) return;

    const float tipW = 214.0f;
    const float padX = 10.0f;
    const float padY = 8.0f;
    IDWriteTextLayout* layout = nullptr;
    if (FAILED(dwrite_factory_->CreateTextLayout(
            text, static_cast<UINT32>(wcslen(text)), fmt_tip_, tipW - padX * 2.0f, 160.0f, &layout))) {
        return;
    }
    DWRITE_TEXT_METRICS tm{};
    layout->GetMetrics(&tm);
    const float boxW = std::min(tipW, tm.width + padX * 2.0f + 2.0f);
    const float boxH = tm.height + padY * 2.0f;

    const Layout L = compute_layout();
    const D2D1_RECT_F icon = info_rect_for(tip_id_, L);

    float left = icon.left;
    float top = icon.bottom + 6.0f;
    if (top + boxH > kLogicalH - 8.0f) {
        top = icon.top - 6.0f - boxH;
    }
    if (left + boxW > kLogicalW - 8.0f) left = kLogicalW - 8.0f - boxW;
    if (left < 8.0f) left = 8.0f;
    if (top < kTitleBarH + 4.0f) top = kTitleBarH + 4.0f;
    if (top + boxH > kLogicalH - 6.0f) top = kLogicalH - 6.0f - boxH;

    const float a = tip_alpha_;
    D2D1_COLOR_F bg = th.cardBg;
    bg.a = a;
    D2D1_COLOR_F border = th.cardBorder;
    border.a = a;
    D2D1_COLOR_F fg = th.textPrimary;
    fg.a = a;

    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(left, top, left + boxW, top + boxH), 8.0f, 8.0f);
    brush_->SetColor(bg);
    rt_->FillRoundedRectangle(rr, brush_);
    brush_->SetColor(border);
    rt_->DrawRoundedRectangle(rr, brush_, 1.0f);
    brush_->SetColor(fg);
    rt_->DrawTextLayout(D2D1::Point2F(left + padX, top + padY), layout, brush_);
    layout->Release();
}

void OptionsWindow::render() {
    create_device_resources();
    if (!rt_ || !brush_) return;

    const ThemePalette th = get_theme(settings_.dark_theme);
    const Layout L = compute_layout();

    rt_->BeginDraw();
    rt_->Clear(th.windowBg);

    draw_custom_titlebar(
        rt_, brush_, fmt_title_, kLogicalW, L"Options", false,
        hover_caption_, press_caption_, th, settings_.dark_theme
    );

    draw_card(L.cardHotkeys, L"HOTKEYS", th);
    brush_->SetColor(th.textPrimary);
    rt_->DrawTextW(L"Recording Hotkey", 16, fmt_label_, L.recLabel, brush_);
    brush_->SetColor(th.textPrimary);
    rt_->DrawTextW(L"Playback Hotkey", 15, fmt_label_, L.playLabel, brush_);
    {
        const std::wstring recText = (capturing_hotkey_ == 1)
            ? L"Press key..."
            : utf8_to_wide(format_hotkey(settings_.record_hotkey));
        const std::wstring playText = (capturing_hotkey_ == 2)
            ? L"Press key..."
            : utf8_to_wide(format_hotkey(settings_.play_hotkey));
        draw_outline_button(L.recHotkeyBtn, recText,
                            hover_id_ == HitId::RecHotkeyBtn, press_id_ == HitId::RecHotkeyBtn,
                            capturing_hotkey_ == 1, false, th);
        draw_outline_button(L.playHotkeyBtn, playText,
                            hover_id_ == HitId::PlayHotkeyBtn, press_id_ == HitId::PlayHotkeyBtn,
                            capturing_hotkey_ == 2, false, th);
    }

    draw_card(L.cardPlayback, L"PLAYBACK", th);
    {
        const bool amountDisabled = settings_.infinite_playback;
        brush_->SetColor(amountDisabled ? th.btnDisabledText : th.textPrimary);
        rt_->DrawTextW(L"Playback Amount", 15, fmt_label_, L.amountLabel, brush_);

        draw_outline_button(L.amountMinusBtn, L"−",
                            hover_id_ == HitId::AmountMinus, press_id_ == HitId::AmountMinus,
                            false, amountDisabled, th, 6.0f);

        const std::wstring shownAmount = amount_focused_ ? amount_text_ : std::to_wstring(settings_.playback_amount);
        draw_outline_button(L.amountBox, shownAmount,
                            hover_id_ == HitId::AmountBox, false,
                            amount_focused_ && !amountDisabled, amountDisabled, th, 6.0f);

        if (amount_focused_ && !amountDisabled && caret_visible_) {
            IDWriteTextLayout* layout = nullptr;
            if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
                    shownAmount.c_str(), static_cast<UINT32>(shownAmount.size()),
                    fmt_btn_, L.amountBox.right - L.amountBox.left, L.amountBox.bottom - L.amountBox.top, &layout))) {
                DWRITE_TEXT_METRICS tm{};
                layout->GetMetrics(&tm);
                const float cx = (L.amountBox.left + L.amountBox.right) * 0.5f + tm.width * 0.5f + 2.0f;
                const float clampedX = std::min(cx, L.amountBox.right - 6.0f);
                brush_->SetColor(th.accent);
                rt_->DrawLine(D2D1::Point2F(clampedX, L.amountBox.top + 6.0f),
                              D2D1::Point2F(clampedX, L.amountBox.bottom - 6.0f), brush_, 1.5f);
                layout->Release();
            }
        }

        draw_outline_button(L.amountPlusBtn, L"+",
                            hover_id_ == HitId::AmountPlus, press_id_ == HitId::AmountPlus,
                            false, amountDisabled, th, 6.0f);

        brush_->SetColor(th.textPrimary);
        rt_->DrawTextW(L"Infinite Playback", 17, fmt_label_, L.infiniteLabel, brush_);
        draw_toggle(L.toggleInfinite, anim_infinite_, hover_id_ == HitId::ToggleInfinite, th);
    }

    draw_card(L.cardBehavior, L"BEHAVIOR", th);
    brush_->SetColor(th.textPrimary);
    rt_->DrawTextW(L"Always on Top", 13, fmt_label_, L.alwaysOnTopLabel, brush_);
    draw_toggle(L.toggleAlwaysOnTop, anim_always_on_top_, hover_id_ == HitId::ToggleAlwaysOnTop, th);
    draw_label_with_info(L.recordMouseLabel, L"Record Mouse Movement", InfoId::RecordMouse, false, th);
    draw_toggle(L.toggleRecordMouse, anim_record_mouse_, hover_id_ == HitId::ToggleRecordMouse, th);
    draw_label_with_info(L.minimizePlaybackLabel, L"Minimize on Playback", InfoId::MinimizePlayback, false, th);
    draw_toggle(L.toggleMinimizePlayback, anim_minimize_playback_, hover_id_ == HitId::ToggleMinimizePlayback, th);

    draw_card(L.cardEngine, L"PRECISION & COMPRESSION", th);
    draw_label_with_info(L.precisionLabel, L"Precision Mode", InfoId::Precision, false, th);
    draw_toggle(L.togglePrecision, anim_precision_, hover_id_ == HitId::TogglePrecision, th);
    draw_label_with_info(L.compressionLabel, L"Lossless Compression", InfoId::Compression, false, th);
    draw_toggle(L.toggleCompression, anim_compression_, hover_id_ == HitId::ToggleCompression, th);

    draw_card(L.cardAppearance, L"APPEARANCE", th);
    brush_->SetColor(th.textPrimary);
    rt_->DrawTextW(L"Dark Theme", 10, fmt_label_, L.darkLabel, brush_);
    draw_toggle(L.toggleDarkTheme, anim_dark_, hover_id_ == HitId::ToggleDarkTheme, th);

    {
        const D2D1_ROUNDED_RECT dataCard = D2D1::RoundedRect(L.cardData, 10.0f, 10.0f);
        brush_->SetColor(th.cardBg);
        rt_->FillRoundedRectangle(dataCard, brush_);
        brush_->SetColor(th.cardBorder);
        rt_->DrawRoundedRectangle(dataCard, brush_, 1.0f);
        brush_->SetColor(th.textPrimary);
        rt_->DrawTextW(L"Data Folder", 11, fmt_label_, L.dataLabel, brush_);
        draw_outline_button(L.changeDataBtn, L"Change...",
                            hover_id_ == HitId::ChangeDataFolder, press_id_ == HitId::ChangeDataFolder,
                            false, false, th);
    }

    // Temporary hotkey notices float over the window and do not reserve footer space.
    if (!notice_text_.empty() && fmt_notice_) {
        const D2D1_RECT_F noticeRect = D2D1::RectF(18.0f, 40.0f, kLogicalW - 18.0f, 64.0f);
        const D2D1_ROUNDED_RECT noticeBg = D2D1::RoundedRect(
            D2D1::RectF(14.0f, 38.0f, kLogicalW - 14.0f, 66.0f), 8.0f, 8.0f);
        brush_->SetColor(th.cardBg);
        rt_->FillRoundedRectangle(noticeBg, brush_);
        brush_->SetColor(notice_is_error_ ? th.recordRed : th.cardBorder);
        rt_->DrawRoundedRectangle(noticeBg, brush_, 1.0f);
        brush_->SetColor(notice_is_error_ ? th.recordRed : th.textSecondary);
        fmt_notice_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        rt_->DrawTextW(notice_text_.c_str(), static_cast<UINT32>(notice_text_.size()), fmt_notice_, noticeRect, brush_);
    }

    {
        const D2D1_ROUNDED_RECT pill = D2D1::RoundedRect(L.versionBtn, 12.0f, 12.0f);
        brush_->SetColor(th.btnBg);
        rt_->FillRoundedRectangle(pill, brush_);
        D2D1_COLOR_F outline = th.btnBorder;
        float stroke = 1.15f;
        if (press_version_) {
            outline = th.btnBorderPress;
            stroke = 1.8f;
        } else if (hover_version_) {
            outline = th.btnBorderHover;
            stroke = 1.6f;
        }
        brush_->SetColor(outline);
        rt_->DrawRoundedRectangle(pill, brush_, stroke);
        const std::wstring label = std::wstring(L"MacroWorks v") + APP_VERSION_W;
        brush_->SetColor(th.textSecondary);
        rt_->DrawTextW(label.c_str(), static_cast<UINT32>(label.size()), fmt_btn_, L.versionBtn, brush_);
    }

    draw_tooltip(th);
    if (hover_id_ == HitId::ChangeDataFolder && fmt_tip_) {
        const std::wstring path = data_folder();
        if (!path.empty() && dwrite_factory_) {
            const float tipW = kLogicalW - 28.0f;
            const float padX = 10.0f;
            const float padY = 7.0f;
            IDWriteTextLayout* layout = nullptr;
            if (SUCCEEDED(dwrite_factory_->CreateTextLayout(
                    path.c_str(), static_cast<UINT32>(path.size()), fmt_tip_,
                    tipW - padX * 2.0f, 80.0f, &layout))) {
                DWRITE_TEXT_METRICS tm{};
                layout->GetMetrics(&tm);
                const float boxW = std::min(tipW, tm.width + padX * 2.0f + 2.0f);
                const float boxH = tm.height + padY * 2.0f;
                float left = L.changeDataBtn.right - boxW;
                if (left < 8.0f) left = 8.0f;
                float top = L.changeDataBtn.top - 6.0f - boxH;
                if (top < kTitleBarH + 4.0f) top = L.changeDataBtn.bottom + 6.0f;
                const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(
                    D2D1::RectF(left, top, left + boxW, top + boxH), 8.0f, 8.0f);
                brush_->SetColor(th.cardBg);
                rt_->FillRoundedRectangle(rr, brush_);
                brush_->SetColor(th.cardBorder);
                rt_->DrawRoundedRectangle(rr, brush_, 1.0f);
                brush_->SetColor(th.textPrimary);
                rt_->DrawTextLayout(D2D1::Point2F(left + padX, top + padY), layout, brush_);
                layout->Release();
            }
        }
    }
    draw_window_border(rt_, brush_, kLogicalW, kLogicalH, th);

    const HRESULT hr = rt_->EndDraw();
    if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
        discard_device_resources();
    }
}

void OptionsWindow::begin_hotkey_capture(bool is_record) {
    commit_amount_text();
    amount_focused_ = false;
    KillTimer(hwnd_, kCaretTimerId);

    capturing_hotkey_ = is_record ? 1 : 2;
    notice_text_ = L"Press a key. Esc cancels.";
    notice_is_error_ = false;
    if (callbacks_.on_hotkey_capture_state) {
        callbacks_.on_hotkey_capture_state(true);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void OptionsWindow::cancel_hotkey_capture() {
    if (capturing_hotkey_ == 0) return;
    capturing_hotkey_ = 0;
    notice_text_.clear();
    notice_is_error_ = false;
    if (callbacks_.on_hotkey_capture_state) {
        callbacks_.on_hotkey_capture_state(false);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool OptionsWindow::handle_hotkey_keydown(WPARAM vk) {
    if (capturing_hotkey_ == 0) return false;

    if (vk == VK_ESCAPE) {
        cancel_hotkey_capture();
        return true;
    }

    if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
        vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
        vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
        vk == VK_LWIN || vk == VK_RWIN) {
        return true;
    }

    const uint32_t code = static_cast<uint32_t>(vk);
    if (!is_valid_hotkey_vk(code)) {
        notice_text_ = L"Unsupported key. Choose F1-F12, A-Z, 0-9, Numpad, or navigation keys.";
        notice_is_error_ = true;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return true;
    }

    uint32_t mods = 0;
    if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) mods |= kModCtrl;
    if ((GetKeyState(VK_MENU)    & 0x8000) != 0) mods |= kModAlt;
    if ((GetKeyState(VK_SHIFT)   & 0x8000) != 0) mods |= kModShift;

    const HotkeyBinding candidate{ code, mods };
    const HotkeyBinding& other = (capturing_hotkey_ == 1) ? settings_.play_hotkey : settings_.record_hotkey;
    if (candidate == other) {
        notice_text_ = L"Record and Play hotkeys must be different.";
        notice_is_error_ = true;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return true;
    }

    AppSettings proposed = settings_;
    if (capturing_hotkey_ == 1) proposed.record_hotkey = candidate;
    else                        proposed.play_hotkey = candidate;

    capturing_hotkey_ = 0;
    if (callbacks_.on_hotkey_capture_state) {
        callbacks_.on_hotkey_capture_state(false);
    }

    if (callbacks_.on_rebind_hotkeys) {
        const std::string err = callbacks_.on_rebind_hotkeys(proposed);
        if (!err.empty()) {
            notice_text_ = utf8_to_wide(err);
            notice_is_error_ = true;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return true;
        }
    }

    settings_ = proposed;
    notice_text_ = L"Hotkey updated to " + utf8_to_wide(format_hotkey(candidate)) + L".";
    notice_is_error_ = false;
    notify_changed();
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void OptionsWindow::commit_amount_text() {
    if (!amount_focused_) return;
    int val = settings_.playback_amount;
    if (!amount_text_.empty()) {
        try {
            long long parsed = std::stoll(amount_text_);
            if (parsed < kMinPlaybackAmount) val = kMinPlaybackAmount;
            else if (parsed > kMaxPlaybackAmount) val = kMaxPlaybackAmount;
            else val = static_cast<int>(parsed);
        } catch (...) {
            val = settings_.playback_amount;
        }
    }
    amount_text_ = std::to_wstring(val);
    if (val != settings_.playback_amount) {
        settings_.playback_amount = val;
        notify_changed();
    }
}

void OptionsWindow::step_amount(int delta) {
    if (settings_.infinite_playback) return;
    const int next = clamp_playback_amount(settings_.playback_amount + delta);
    if (next != settings_.playback_amount) {
        settings_.playback_amount = next;
        amount_text_ = std::to_wstring(next);
        notify_changed();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}


void OptionsWindow::choose_data_folder() {
    commit_amount_text();
    amount_focused_ = false;
    if (callbacks_.on_modal_dialog) callbacks_.on_modal_dialog(true);

    std::wstring picked;
    const bool ok = pick_data_folder(hwnd_, picked);

    if (callbacks_.on_modal_dialog) callbacks_.on_modal_dialog(false);

    if (!ok) return;

    std::string error;
    if (!change_data_folder(picked, error)) {
        notice_text_ = utf8_to_wide(error.empty() ? "Could not change the data folder." : error);
        notice_is_error_ = true;
        log_line("Data folder change failed: " + error);
    } else {
        notify_changed();
        notice_text_.clear();
        notice_is_error_ = false;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void OptionsWindow::notify_changed() {
    if (callbacks_.on_settings_changed) {
        callbacks_.on_settings_changed(settings_);
    }
}

void OptionsWindow::start_anim_timer() {
    if (hwnd_ && !anim_timer_running_) {
        SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
        anim_timer_running_ = true;
    }
}

void OptionsWindow::set_info_hover(InfoId id) {
    if (id == hover_info_) return;
    hover_info_ = id;
    if (id != InfoId::None) tip_id_ = id;
    if (hwnd_ && !tip_timer_running_) {
        SetTimer(hwnd_, kTipTimerId, 16, nullptr);
        tip_timer_running_ = true;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void OptionsWindow::on_click(HitId id) {
    if (id != HitId::AmountBox && amount_focused_) {
        commit_amount_text();
        amount_focused_ = false;
        KillTimer(hwnd_, kCaretTimerId);
    }
    if (id != HitId::RecHotkeyBtn && id != HitId::PlayHotkeyBtn && capturing_hotkey_ != 0) {
        cancel_hotkey_capture();
    }

    switch (id) {
        case HitId::RecHotkeyBtn:
            if (capturing_hotkey_ == 1) cancel_hotkey_capture();
            else begin_hotkey_capture(true);
            break;
        case HitId::PlayHotkeyBtn:
            if (capturing_hotkey_ == 2) cancel_hotkey_capture();
            else begin_hotkey_capture(false);
            break;
        case HitId::AmountBox:
            if (!settings_.infinite_playback) {
                amount_focused_ = true;
                caret_visible_ = true;
                amount_text_ = std::to_wstring(settings_.playback_amount);
                SetTimer(hwnd_, kCaretTimerId, 520, nullptr);
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            break;
        case HitId::AmountMinus:
            step_amount(-1);
            break;
        case HitId::AmountPlus:
            step_amount(+1);
            break;
        case HitId::ToggleInfinite:
            settings_.infinite_playback = !settings_.infinite_playback;
            notice_text_.clear();
            notify_changed();
            start_anim_timer();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::TogglePrecision:
            settings_.precision_mode = !settings_.precision_mode;
            notice_text_.clear();
            notify_changed();
            start_anim_timer();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::ToggleCompression:
            settings_.lossless_compress = !settings_.lossless_compress;
            notice_text_.clear();
            notify_changed();
            start_anim_timer();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::ToggleAlwaysOnTop:
            settings_.always_on_top = !settings_.always_on_top;
            notice_text_.clear();
            notify_changed();
            start_anim_timer();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::ToggleRecordMouse:
            settings_.record_mouse_movement = !settings_.record_mouse_movement;
            notice_text_.clear();
            notify_changed();
            start_anim_timer();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::ToggleMinimizePlayback:
            settings_.minimize_on_playback = !settings_.minimize_on_playback;
            notice_text_.clear();
            notify_changed();
            start_anim_timer();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        case HitId::ChangeDataFolder:
            choose_data_folder();
            break;
        case HitId::VersionLink:
            ShellExecuteW(nullptr, L"open", RELEASE_URL, nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case HitId::ToggleDarkTheme:
            settings_.dark_theme = !settings_.dark_theme;
            apply_custom_frame(hwnd_, settings_.dark_theme);
            notice_text_.clear();
            notify_changed();
            start_anim_timer();
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
        default:
            InvalidateRect(hwnd_, nullptr, FALSE);
            break;
    }
}

LRESULT CALLBACK OptionsWindow::wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    OptionsWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<OptionsWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<OptionsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) return self->handle_message(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT OptionsWindow::handle_message(UINT msg, WPARAM wParam, LPARAM lParam) {
    const float scale = static_cast<float>(dpi_) / 96.0f;

    switch (msg) {
        case WM_NCCALCSIZE:
            return custom_frame_nccalcsize(hwnd_, wParam, lParam);

        case WM_NCHITTEST:
            return custom_frame_nchittest(hwnd_, lParam, dpi_, kLogicalW, false);

        case WM_NCACTIVATE:
            return TRUE;

        case WM_NCPAINT:
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd_, &ps);
            render();
            EndPaint(hwnd_, &ps);
            return 0;
        }

        case WM_SIZE:
            if (rt_) {
                rt_->Resize(D2D1::SizeU(LOWORD(lParam), HIWORD(lParam)));
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_DPICHANGED: {
            update_dpi(HIWORD(wParam));
            size_client_to_logical(hwnd_, kLogicalW, kLogicalH, dpi_, false);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (!tracking_mouse_) {
                TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd_, 0 };
                TrackMouseEvent(&tme);
                tracking_mouse_ = true;
            }
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale;
            const CaptionBtn cap = hit_caption_button(x, y, kLogicalW, false);
            const InfoId info = (cap == CaptionBtn::None) ? hit_info(x, y) : InfoId::None;
            const HitId next = (cap == CaptionBtn::None && info == InfoId::None) ? hit_test(x, y) : HitId::None;

            if (cap != hover_caption_) {
                hover_caption_ = cap;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            set_info_hover(info);
            const bool versionHover = (next == HitId::VersionLink);
            if (versionHover != hover_version_) {
                hover_version_ = versionHover;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            if (next != hover_id_) {
                hover_id_ = next;
                SetCursor(LoadCursorW(nullptr, next == HitId::None ? IDC_ARROW :
                                      (next == HitId::AmountBox ? IDC_IBEAM : IDC_HAND)));
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }

        case WM_MOUSELEAVE:
            tracking_mouse_ = false;
            hover_id_ = HitId::None;
            hover_version_ = false;
            hover_caption_ = CaptionBtn::None;
            set_info_hover(InfoId::None);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_LBUTTONDOWN: {
            SetCapture(hwnd_);
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale;
            press_caption_ = hit_caption_button(x, y, kLogicalW, false);
            press_id_ = (press_caption_ == CaptionBtn::None) ? hit_test(x, y) : HitId::None;
            press_version_ = (press_id_ == HitId::VersionLink);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONUP: {
            if (GetCapture() == hwnd_) ReleaseCapture();
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale;
            const CaptionBtn cap = hit_caption_button(x, y, kLogicalW, false);
            const CaptionBtn pressedCap = press_caption_;
            press_caption_ = CaptionBtn::None;

            const HitId released = hit_test(x, y);
            const HitId clicked = (released == press_id_) ? released : HitId::None;
            press_id_ = HitId::None;
            press_version_ = false;

            if (pressedCap == CaptionBtn::Close && cap == CaptionBtn::Close) {
                DestroyWindow(hwnd_);
                return 0;
            }
            on_click(clicked);
            return 0;
        }

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            if (capturing_hotkey_ != 0) {
                handle_hotkey_keydown(wParam);
                return 0;
            }
            if (amount_focused_) {
                if (wParam == VK_RETURN || wParam == VK_ESCAPE) {
                    if (wParam == VK_ESCAPE) {
                        amount_text_ = std::to_wstring(settings_.playback_amount);
                    } else {
                        commit_amount_text();
                    }
                    amount_focused_ = false;
                    KillTimer(hwnd_, kCaretTimerId);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
                if (wParam == VK_BACK) {
                    if (!amount_text_.empty()) amount_text_.pop_back();
                    caret_visible_ = true;
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
                if (wParam == VK_UP) {
                    commit_amount_text();
                    step_amount(+1);
                    return 0;
                }
                if (wParam == VK_DOWN) {
                    commit_amount_text();
                    step_amount(-1);
                    return 0;
                }
            } else if (wParam == VK_ESCAPE) {
                DestroyWindow(hwnd_);
                return 0;
            }
            break;
        }

        case WM_CHAR: {
            if (amount_focused_ && capturing_hotkey_ == 0) {
                const wchar_t ch = static_cast<wchar_t>(wParam);
                if (ch >= L'0' && ch <= L'9') {
                    if (amount_text_.size() < 5) {
                        if (amount_text_ == L"0") amount_text_.clear();
                        amount_text_.push_back(ch);
                        caret_visible_ = true;
                        if (!amount_text_.empty()) {
                            try {
                                long long parsed = std::stoll(amount_text_);
                                int val = settings_.playback_amount;
                                if (parsed < kMinPlaybackAmount) val = kMinPlaybackAmount;
                                else if (parsed > kMaxPlaybackAmount) val = kMaxPlaybackAmount;
                                else val = static_cast<int>(parsed);
                                if (val != settings_.playback_amount) {
                                    settings_.playback_amount = val;
                                    notify_changed();
                                }
                            } catch (...) {
                            }
                        }
                        InvalidateRect(hwnd_, nullptr, FALSE);
                    }
                    return 0;
                }
            }
            break;
        }

        case WM_TIMER: {
            if (wParam == kAnimTimerId) {
                bool moving = false;
                moving |= step_towards(anim_infinite_,    settings_.infinite_playback ? 1.0f : 0.0f, 0.30f);
                moving |= step_towards(anim_precision_,   settings_.precision_mode    ? 1.0f : 0.0f, 0.30f);
                moving |= step_towards(anim_compression_, settings_.lossless_compress ? 1.0f : 0.0f, 0.30f);
                moving |= step_towards(anim_dark_,        settings_.dark_theme        ? 1.0f : 0.0f, 0.30f);
                moving |= step_towards(anim_always_on_top_, settings_.always_on_top ? 1.0f : 0.0f, 0.30f);
                moving |= step_towards(anim_record_mouse_, settings_.record_mouse_movement ? 1.0f : 0.0f, 0.30f);
                moving |= step_towards(anim_minimize_playback_, settings_.minimize_on_playback ? 1.0f : 0.0f, 0.30f);
                if (!moving) {
                    KillTimer(hwnd_, kAnimTimerId);
                    anim_timer_running_ = false;
                }
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if (wParam == kCaretTimerId) {
                caret_visible_ = !caret_visible_;
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if (wParam == kTipTimerId) {
                const float target = (hover_info_ != InfoId::None) ? 1.0f : 0.0f;
                const bool moving = step_towards(tip_alpha_, target, 0.35f);
                if (!moving) {
                    KillTimer(hwnd_, kTipTimerId);
                    tip_timer_running_ = false;
                }
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_KILLFOCUS:
        case WM_ACTIVATE:
            if (msg == WM_KILLFOCUS || LOWORD(wParam) == WA_INACTIVE) {
                if (amount_focused_) {
                    commit_amount_text();
                    amount_focused_ = false;
                    KillTimer(hwnd_, kCaretTimerId);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
            }
            break;

        case WM_DESTROY: {
            commit_amount_text();
            amount_focused_ = false;
            cancel_hotkey_capture();
            KillTimer(hwnd_, kAnimTimerId);
            KillTimer(hwnd_, kCaretTimerId);
            KillTimer(hwnd_, kTipTimerId);
            anim_timer_running_ = false;
            tip_timer_running_ = false;
            discard_device_resources();
            hwnd_ = nullptr;
            return 0;
        }
    }

    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

} // namespace mw

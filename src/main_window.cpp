#include "main_window.h"
#include "data_folder.h"
#include "logger.h"
#include "settings_win.h"
#include "macro_io.h"
#include "settings_win.h"

#include <algorithm>
#include <cmath>
#include <windowsx.h>

namespace mw {

namespace {

const wchar_t* kMainClassName = L"MacroWorksMainWndClass";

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

UINT to_win32_mods(uint32_t mods) noexcept {
    UINT m = MOD_NOREPEAT;
    if (mods & kModAlt)   m |= MOD_ALT;
    if (mods & kModCtrl)  m |= MOD_CONTROL;
    if (mods & kModShift) m |= MOD_SHIFT;
    return m;
}

float measure_text(IDWriteFactory* factory, IDWriteTextFormat* fmt, const std::wstring& text, float maxW, float maxH) {
    if (!factory || !fmt || text.empty()) return 0.0f;
    IDWriteTextLayout* layout = nullptr;
    float width = 0.0f;
    if (SUCCEEDED(factory->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), fmt, maxW, maxH, &layout))) {
        DWRITE_TEXT_METRICS tm{};
        layout->GetMetrics(&tm);
        width = tm.width;
        layout->Release();
    }
    return width;
}

} // namespace

MainWindow::MainWindow(ID2D1Factory* d2d_factory, IDWriteFactory* dwrite_factory)
    : d2d_factory_(d2d_factory), dwrite_factory_(dwrite_factory) {
    create_text_formats();
    if (d2d_factory_) {
        D2D1_STROKE_STYLE_PROPERTIES props = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND,
            D2D1_CAP_STYLE_ROUND,
            D2D1_CAP_STYLE_ROUND,
            D2D1_LINE_JOIN_ROUND
        );
        d2d_factory_->CreateStrokeStyle(props, nullptr, 0, &round_stroke_);
    }
    options_wnd_ = std::make_unique<OptionsWindow>(d2d_factory_, dwrite_factory_);
}

MainWindow::~MainWindow() {
    player_.stop();
    if (recorder_.is_recording()) recorder_.stop();
    if (options_wnd_) options_wnd_->close();
    discard_device_resources();
    discard_text_formats();
    if (round_stroke_) { round_stroke_->Release(); round_stroke_ = nullptr; }
}

void MainWindow::create_text_formats() {
    if (!dwrite_factory_) return;

    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        12.5f, L"en-us", &fmt_title_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        11.0f, L"en-us", &fmt_hint_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        12.0f, L"en-us", &fmt_btn_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        11.0f, L"en-us", &fmt_footer_
    );
    dwrite_factory_->CreateTextFormat(
        L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
        11.0f, L"en-us", &fmt_precision_
    );

    if (fmt_title_) fmt_title_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (fmt_hint_) {
        fmt_hint_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        fmt_hint_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    if (fmt_btn_) {
        fmt_btn_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        fmt_btn_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    if (fmt_footer_) fmt_footer_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (fmt_precision_) fmt_precision_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void MainWindow::discard_text_formats() {
    auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
    rel(fmt_title_);
    rel(fmt_hint_);
    rel(fmt_btn_);
    rel(fmt_footer_);
    rel(fmt_precision_);
}

void MainWindow::create_device_resources() {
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

void MainWindow::discard_device_resources() {
    if (brush_) { brush_->Release(); brush_ = nullptr; }
    if (rt_)    { rt_->Release();    rt_ = nullptr; }
}

bool MainWindow::create(HINSTANCE hInst, int nCmdShow) {
    initialize_data_folder();
    migrate_legacy_settings_beside_exe();
    settings_ = load_settings_from_disk();
    {
        wchar_t exe[MAX_PATH * 4] = {};
        GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(sizeof(exe) / sizeof(exe[0])));
        auto wide_utf8 = [](const std::wstring& s) {
            if (s.empty()) return std::string();
            const int len = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
            std::string out(static_cast<size_t>(len), '\0');
            WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len, nullptr, nullptr);
            return out;
        };
        log_line("MacroWorks started");
        log_line("Executable: " + wide_utf8(exe));
        log_line("Data folder: " + wide_utf8(data_folder()));
        log_line("Settings loaded from " + wide_utf8(settings_file_path()));
    }

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = MainWindow::wnd_proc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hIconSm       = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.lpszClassName = kMainClassName;
    if (!RegisterClassExW(&wc)) return false;

    const UINT sysDpi = GetDpiForSystem();
    dpi_ = sysDpi ? sysDpi : 96;
    const float scale = static_cast<float>(dpi_) / 96.0f;

    hwnd_ = CreateWindowExW(
        0, kMainClassName, L"MacroWorks",
        kCustomFrameStyle,
        CW_USEDEFAULT, CW_USEDEFAULT,
        static_cast<int>(std::lround(kLogicalW * scale)),
        static_cast<int>(std::lround(kLogicalH * scale)),
        nullptr, nullptr, hInst, this
    );
    if (!hwnd_) return false;

    const UINT actualDpi = GetDpiForWindow(hwnd_);
    if (actualDpi) dpi_ = actualDpi;

    apply_custom_frame(hwnd_, settings_.dark_theme);
    size_client_to_logical(hwnd_, kLogicalW, kLogicalH, dpi_, true);

    recorder_.set_excluded_windows(hwnd_, nullptr);
    recorder_.set_excluded_hotkeys(settings_.record_hotkey, settings_.play_hotkey);
    apply_behavior_settings();

    const std::string hkErr = register_hotkeys(settings_);

    ShowWindow(hwnd_, nCmdShow);
    UpdateWindow(hwnd_);

    if (!hkErr.empty()) {
        show_error(utf8_to_wide(hkErr));
    }
    return true;
}

void MainWindow::update_dpi(UINT new_dpi) {
    if (new_dpi == 0) return;
    dpi_ = new_dpi;
    if (rt_) {
        rt_->SetDpi(static_cast<float>(dpi_), static_cast<float>(dpi_));
    }
}

D2D1_RECT_F MainWindow::button_rect(int idx) const noexcept {
    const float padX = 16.0f;
    const float gap  = 10.0f;
    const float btnW = (kLogicalW - padX * 2.0f - gap * (BtnCount - 1)) / static_cast<float>(BtnCount);
    const float left = padX + static_cast<float>(idx) * (btnW + gap);
    return D2D1::RectF(left, 48.0f, left + btnW, 126.0f);
}

int MainWindow::hit_test_button(float x, float y) const noexcept {
    for (int i = 0; i < BtnCount; ++i) {
        if (pt_in_rect(button_rect(i), x, y)) return i;
    }
    return -1;
}

bool MainWindow::is_button_enabled(int idx) const noexcept {
    const bool rec  = recorder_.is_recording();
    const bool play = player_.is_playing();
    switch (idx) {
        case BtnRecord:  return !play;
        case BtnPlay:    return play || (!rec && !recording_.empty());
        case BtnImport:  return !rec && !play;
        case BtnExport:  return !rec && !play && !recording_.empty();
        case BtnOptions: return true;
        default:         return false;
    }
}

void MainWindow::draw_button_icon(int idx, float cx, float cy, const D2D1_COLOR_F& color, const ThemePalette& th) {
    (void)th;
    brush_->SetColor(color);
    const float sw = 1.75f;

    switch (idx) {
        case BtnRecord: {
            if (recorder_.is_recording()) {
                const D2D1_ROUNDED_RECT sq = D2D1::RoundedRect(
                    D2D1::RectF(cx - 7.0f, cy - 7.0f, cx + 7.0f, cy + 7.0f), 2.5f, 2.5f
                );
                rt_->FillRoundedRectangle(sq, brush_);
            } else {
                // Standard monochrome record icon: ring + filled dot in the same icon color.
                rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 9.0f, 9.0f), brush_, sw);
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 4.2f, 4.2f), brush_);
            }
            break;
        }

        case BtnPlay: {
            if (player_.is_playing()) {
                const D2D1_ROUNDED_RECT sq = D2D1::RoundedRect(
                    D2D1::RectF(cx - 7.0f, cy - 7.0f, cx + 7.0f, cy + 7.0f), 2.5f, 2.5f
                );
                rt_->FillRoundedRectangle(sq, brush_);
            } else {
                ID2D1PathGeometry* geo = nullptr;
                if (SUCCEEDED(d2d_factory_->CreatePathGeometry(&geo))) {
                    ID2D1GeometrySink* sink = nullptr;
                    if (SUCCEEDED(geo->Open(&sink))) {
                        sink->BeginFigure(D2D1::Point2F(cx - 5.5f, cy - 8.5f), D2D1_FIGURE_BEGIN_HOLLOW);
                        sink->AddLine(D2D1::Point2F(cx + 8.0f, cy));
                        sink->AddLine(D2D1::Point2F(cx - 5.5f, cy + 8.5f));
                        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                        sink->Close();
                        sink->Release();
                    }
                    rt_->DrawGeometry(geo, brush_, sw, round_stroke_);
                    geo->Release();
                }
            }
            break;
        }

        case BtnImport: {
            rt_->DrawLine(D2D1::Point2F(cx, cy - 8.5f), D2D1::Point2F(cx, cy + 3.0f), brush_, sw, round_stroke_);
            rt_->DrawLine(D2D1::Point2F(cx - 4.0f, cy - 1.0f), D2D1::Point2F(cx, cy + 3.2f), brush_, sw, round_stroke_);
            rt_->DrawLine(D2D1::Point2F(cx + 4.0f, cy - 1.0f), D2D1::Point2F(cx, cy + 3.2f), brush_, sw, round_stroke_);

            ID2D1PathGeometry* geo = nullptr;
            if (SUCCEEDED(d2d_factory_->CreatePathGeometry(&geo))) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(geo->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(cx - 8.5f, cy + 3.0f), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddLine(D2D1::Point2F(cx - 8.5f, cy + 8.0f));
                    sink->AddLine(D2D1::Point2F(cx + 8.5f, cy + 8.0f));
                    sink->AddLine(D2D1::Point2F(cx + 8.5f, cy + 3.0f));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    sink->Release();
                }
                rt_->DrawGeometry(geo, brush_, sw, round_stroke_);
                geo->Release();
            }
            break;
        }

        case BtnExport: {
            rt_->DrawLine(D2D1::Point2F(cx, cy + 3.0f), D2D1::Point2F(cx, cy - 8.5f), brush_, sw, round_stroke_);
            rt_->DrawLine(D2D1::Point2F(cx - 4.0f, cy - 4.5f), D2D1::Point2F(cx, cy - 8.5f), brush_, sw, round_stroke_);
            rt_->DrawLine(D2D1::Point2F(cx + 4.0f, cy - 4.5f), D2D1::Point2F(cx, cy - 8.5f), brush_, sw, round_stroke_);

            ID2D1PathGeometry* geo = nullptr;
            if (SUCCEEDED(d2d_factory_->CreatePathGeometry(&geo))) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(geo->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(cx - 8.5f, cy + 3.0f), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddLine(D2D1::Point2F(cx - 8.5f, cy + 8.0f));
                    sink->AddLine(D2D1::Point2F(cx + 8.5f, cy + 8.0f));
                    sink->AddLine(D2D1::Point2F(cx + 8.5f, cy + 3.0f));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    sink->Release();
                }
                rt_->DrawGeometry(geo, brush_, sw, round_stroke_);
                geo->Release();
            }
            break;
        }

        case BtnOptions: {
            const float ys[3]   = { cy - 6.0f, cy, cy + 6.0f };
            const float knob[3] = { cx - 3.5f, cx + 3.5f, cx - 1.5f };
            for (int i = 0; i < 3; ++i) {
                rt_->DrawLine(D2D1::Point2F(cx - 8.5f, ys[i]), D2D1::Point2F(cx + 8.5f, ys[i]), brush_, 1.5f, round_stroke_);
                brush_->SetColor(th.btnBg);
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knob[i], ys[i]), 2.7f, 2.7f), brush_);
                brush_->SetColor(color);
                rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(knob[i], ys[i]), 2.7f, 2.7f), brush_, 1.5f);
            }
            break;
        }
    }
}

void MainWindow::draw_button(int idx, const ThemePalette& th) {
    const D2D1_RECT_F r = button_rect(idx);
    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, 10.0f, 10.0f);
    const bool enabled = is_button_enabled(idx);
    const bool pressed = enabled && (press_btn_ == idx);
    const bool activeRec  = (idx == BtnRecord && recorder_.is_recording());
    const bool activePlay = (idx == BtnPlay && player_.is_playing());

    brush_->SetColor(th.btnBg);
    rt_->FillRoundedRectangle(rr, brush_);

    D2D1_COLOR_F outline = th.btnBorder;
    float strokeW = 1.25f;

    if (!enabled) {
        outline = th.btnDisabledBorder;
        strokeW = 1.0f;
    } else if (activeRec) {
        outline = th.recordRed;
        strokeW = 2.0f;
    } else if (activePlay) {
        outline = th.accent;
        strokeW = 2.0f;
    } else if (pressed) {
        outline = th.btnBorderPress;
        strokeW = 2.0f;
    } else {
        const float t = hover_anim_[idx];
        outline = lerp_color(th.btnBorder, th.btnBorderHover, t);
        strokeW = 1.25f + 0.6f * t;
    }

    brush_->SetColor(outline);
    rt_->DrawRoundedRectangle(rr, brush_, strokeW);

    const float cx = (r.left + r.right) * 0.5f;
    const float iconCy = r.top + 30.0f;
    const D2D1_COLOR_F iconCol = enabled ? th.btnIcon : th.btnDisabledText;
    draw_button_icon(idx, cx, iconCy, iconCol, th);

    const wchar_t* label = L"";
    switch (idx) {
        case BtnRecord:  label = activeRec  ? L"Stop" : L"Record"; break;
        case BtnPlay:    label = activePlay ? L"Stop" : L"Play";   break;
        case BtnImport:  label = L"Import";  break;
        case BtnExport:  label = L"Export";  break;
        case BtnOptions: label = L"Options"; break;
    }

    brush_->SetColor(enabled ? th.btnText : th.btnDisabledText);
    const D2D1_RECT_F tr = D2D1::RectF(r.left + 4.0f, r.bottom - 26.0f, r.right - 4.0f, r.bottom - 6.0f);
    rt_->DrawTextW(label, static_cast<UINT32>(wcslen(label)), fmt_btn_, tr, brush_);
}

void MainWindow::draw_heart(float cx, float cy, float s, const D2D1_COLOR_F& color) {
    ID2D1PathGeometry* geo = nullptr;
    if (FAILED(d2d_factory_->CreatePathGeometry(&geo))) return;

    ID2D1GeometrySink* sink = nullptr;
    if (SUCCEEDED(geo->Open(&sink))) {
        sink->BeginFigure(D2D1::Point2F(cx, cy + s * 0.55f), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddBezier(D2D1::BezierSegment(
            D2D1::Point2F(cx - s * 0.95f, cy + s * 0.05f),
            D2D1::Point2F(cx - s * 0.85f, cy - s * 0.72f),
            D2D1::Point2F(cx,             cy - s * 0.22f)
        ));
        sink->AddBezier(D2D1::BezierSegment(
            D2D1::Point2F(cx + s * 0.85f, cy - s * 0.72f),
            D2D1::Point2F(cx + s * 0.95f, cy + s * 0.05f),
            D2D1::Point2F(cx,             cy + s * 0.55f)
        ));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        sink->Release();
    }

    brush_->SetColor(color);
    rt_->FillGeometry(geo, brush_);
    geo->Release();
}

void MainWindow::render() {
    create_device_resources();
    if (!rt_ || !brush_) return;

    const ThemePalette th = get_theme(settings_.dark_theme);

    rt_->BeginDraw();
    rt_->Clear(th.windowBg);

    draw_custom_titlebar(
        rt_, brush_, fmt_title_, kLogicalW, L"MacroWorks", true,
        hover_caption_, press_caption_, th, settings_.dark_theme
    );

    for (int i = 0; i < BtnCount; ++i) {
        draw_button(i, th);
    }

    brush_->SetColor(th.divider);
    rt_->DrawLine(D2D1::Point2F(16.0f, 140.0f), D2D1::Point2F(kLogicalW - 16.0f, 140.0f), brush_, 1.0f);

    const float footerTop = 144.0f;
    const float footerBot = 168.0f;
    const float footerMid = (footerTop + footerBot) * 0.5f;

    float leftUsed = 16.0f;
    if (settings_.precision_mode) {
        brush_->SetColor(th.precisionPink);
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(22.0f, footerMid), 3.2f, 3.2f), brush_);
        const D2D1_RECT_F prRect = D2D1::RectF(30.0f, footerTop, 118.0f, footerBot);
        rt_->DrawTextW(L"Precision", 9, fmt_precision_, prRect, brush_);
        leftUsed = 112.0f;
    }

    const std::wstring hkHint =
        utf8_to_wide(format_hotkey(settings_.record_hotkey)) + L" Rec · " +
        utf8_to_wide(format_hotkey(settings_.play_hotkey)) + L" Play";
    const float hintW = measure_text(dwrite_factory_, fmt_hint_, hkHint, 260.0f, footerBot - footerTop);
    const float hintRight = kLogicalW - 16.0f;
    const float hintLeft = hintRight - hintW;
    brush_->SetColor(th.textMuted);
    rt_->DrawTextW(hkHint.c_str(), static_cast<UINT32>(hkHint.size()), fmt_hint_,
                   D2D1::RectF(hintLeft - 2.0f, footerTop, hintRight, footerBot), brush_);

    const wchar_t* brand = L"Made by pixelat3 ";
    const UINT32 brandLen = static_cast<UINT32>(wcslen(brand));
    IDWriteTextLayout* layout = nullptr;
    if (SUCCEEDED(dwrite_factory_->CreateTextLayout(brand, brandLen, fmt_footer_, 240.0f, footerBot - footerTop, &layout))) {
        DWRITE_TEXT_METRICS tm{};
        layout->GetMetrics(&tm);
        const float heartW = 11.0f;
        const float totalW = tm.width + heartW;
        float startX = (kLogicalW - totalW) * 0.5f;
        const float minX = leftUsed + 8.0f;
        const float maxX = hintLeft - 8.0f - totalW;
        if (startX < minX) startX = minX;
        if (startX > maxX && maxX > minX) startX = maxX;
        brush_->SetColor(th.textMuted);
        rt_->DrawTextLayout(D2D1::Point2F(startX, footerTop), layout, brush_);
        draw_heart(startX + tm.width + heartW * 0.5f, footerMid + 0.5f, 5.8f, th.heartRed);
        layout->Release();
    }

    draw_window_border(rt_, brush_, kLogicalW, kLogicalH, th);

    const HRESULT hr = rt_->EndDraw();
    if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
        discard_device_resources();
    }
}

void MainWindow::show_error(const std::wstring& text) {
    MessageBoxW(hwnd_, text.c_str(), L"MacroWorks", MB_OK | MB_ICONWARNING);
}

void MainWindow::start_anim_timer() {
    if (hwnd_ && !anim_timer_running_) {
        SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
        anim_timer_running_ = true;
    }
}

void MainWindow::unregister_hotkeys() {
    if (!hwnd_) return;
    UnregisterHotKey(hwnd_, kHotkeyRecordId);
    UnregisterHotKey(hwnd_, kHotkeyPlayId);
}

std::string MainWindow::register_hotkeys(const AppSettings& s) {
    if (!hwnd_) return "";
    unregister_hotkeys();

    std::string err;
    if (!RegisterHotKey(hwnd_, kHotkeyRecordId, to_win32_mods(s.record_hotkey.modifiers), s.record_hotkey.vk)) {
        err = "Could not register Record hotkey (" + format_hotkey(s.record_hotkey) + ") — in use by another app.";
    }
    if (!RegisterHotKey(hwnd_, kHotkeyPlayId, to_win32_mods(s.play_hotkey.modifiers), s.play_hotkey.vk)) {
        if (!err.empty()) err += " ";
        err += "Could not register Play hotkey (" + format_hotkey(s.play_hotkey) + ") — in use by another app.";
    }
    return err;
}


void MainWindow::suspend_topmost_for_dialog(bool dialog_open) {
    if (!settings_.always_on_top) return;
    const HWND insertAfter = dialog_open ? HWND_NOTOPMOST : HWND_TOPMOST;
    const UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    if (hwnd_) SetWindowPos(hwnd_, insertAfter, 0, 0, 0, 0, flags);
    if (options_wnd_ && options_wnd_->is_open()) {
        SetWindowPos(options_wnd_->hwnd(), insertAfter, 0, 0, 0, 0, flags);
    }
}

void MainWindow::apply_always_on_top() {
    const HWND insertAfter = settings_.always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST;
    const UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    if (hwnd_) {
        SetWindowPos(hwnd_, insertAfter, 0, 0, 0, 0, flags);
    }
    if (options_wnd_ && options_wnd_->is_open()) {
        SetWindowPos(options_wnd_->hwnd(), insertAfter, 0, 0, 0, 0, flags);
    }
}

void MainWindow::apply_behavior_settings() {
    recorder_.set_record_mouse_movement(settings_.record_mouse_movement);
    apply_always_on_top();
}

void MainWindow::minimize_for_playback() {
    if (!settings_.minimize_on_playback || !hwnd_) return;
    options_hidden_for_playback_ = false;
    if (options_wnd_ && options_wnd_->is_open()) {
        ShowWindow(options_wnd_->hwnd(), SW_HIDE);
        options_hidden_for_playback_ = true;
    }
    ShowWindow(hwnd_, SW_MINIMIZE);
    minimized_for_playback_ = true;
}

void MainWindow::restore_after_playback() {
    if (!minimized_for_playback_) return;
    minimized_for_playback_ = false;
    if (hwnd_) {
        ShowWindow(hwnd_, SW_RESTORE);
    }
    if (options_hidden_for_playback_ && options_wnd_ && options_wnd_->is_open()) {
        ShowWindow(options_wnd_->hwnd(), SW_SHOWNOACTIVATE);
        apply_always_on_top();
    }
    options_hidden_for_playback_ = false;
}

void MainWindow::apply_settings(const AppSettings& next) {
    settings_ = next;
    sanitize_settings(settings_);
    if (save_settings_to_disk(settings_)) {
        log_line("Settings saved");
    } else {
        log_line("Failed to save settings");
    }
    recorder_.set_excluded_hotkeys(settings_.record_hotkey, settings_.play_hotkey);
    apply_custom_frame(hwnd_, settings_.dark_theme);
    apply_behavior_settings();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::toggle_record() {
    if (player_.is_playing()) return;

    if (recorder_.is_recording()) {
        recording_ = recorder_.stop();
        log_line("Recording stopped, events: " + std::to_string(recording_.events.size()));
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }

    recorder_.set_excluded_windows(hwnd_, options_wnd_ ? options_wnd_->hwnd() : nullptr);
    recorder_.set_excluded_hotkeys(settings_.record_hotkey, settings_.play_hotkey);

    const bool started = recorder_.start([hwnd = hwnd_](size_t count) {
        if (hwnd) PostMessageW(hwnd, kMsgRecCount, static_cast<WPARAM>(count), 0);
    });

    if (!started) {
        log_line("Recording failed to start");
        show_error(L"Failed to install input hooks.");
        return;
    }
    log_line("Recording started");
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::toggle_play() {
    if (recorder_.is_recording()) return;

    if (player_.is_playing()) {
        player_.stop();
        log_line("Playback stopped");
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }

    if (recording_.empty()) {
        show_error(L"Record or import a macro first.");
        return;
    }

    PlaybackConfig cfg{};
    cfg.repeat_count   = settings_.playback_amount;
    cfg.infinite       = settings_.infinite_playback;
    cfg.precision_mode = settings_.precision_mode;

    const bool started = player_.start(recording_, cfg, [hwnd = hwnd_](const PlaybackProgress& p) {
        if (!hwnd) return;
        auto* copy = new PlaybackProgress(p);
        if (!PostMessageW(hwnd, kMsgPlayProgress, 0, reinterpret_cast<LPARAM>(copy))) {
            delete copy;
        }
    });

    if (!started) {
        log_line("Playback failed to start");
        show_error(L"Playback is already running.");
        return;
    }
    log_line("Playback started");
    minimize_for_playback();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::do_import() {
    if (recorder_.is_recording() || player_.is_playing()) return;

    MacroRecording loaded;
    suspend_topmost_for_dialog(true);
    const IoResult res = import_macro_dialog(hwnd_, loaded);
    suspend_topmost_for_dialog(false);
    if (res.cancelled) return;

    if (!res.ok) {
        log_line("Import failed: " + res.error);
        show_error(utf8_to_wide(res.error));
        return;
    }

    recording_ = std::move(loaded);
    log_line("Imported macro, events: " + std::to_string(recording_.events.size()));
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::do_export() {
    if (recorder_.is_recording() || player_.is_playing() || recording_.empty()) return;

    suspend_topmost_for_dialog(true);
    const IoResult res = export_macro_dialog(hwnd_, recording_, settings_.lossless_compress);
    suspend_topmost_for_dialog(false);
    if (res.cancelled) return;

    if (!res.ok) {
        log_line("Export failed: " + res.error);
        show_error(utf8_to_wide(res.error));
        return;
    }
    log_line("Exported macro");
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::open_options() {
    if (!options_wnd_) return;

    if (options_wnd_->is_open()) {
        options_wnd_->close();
        recorder_.set_excluded_windows(hwnd_, nullptr);
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }

    OptionsWindow::Callbacks cb;
    cb.on_settings_changed = [this](const AppSettings& next) {
        apply_settings(next);
    };
    cb.on_modal_dialog = [this](bool open) {
        suspend_topmost_for_dialog(open);
    };
    cb.on_hotkey_capture_state = [this](bool capturing) {
        if (capturing) {
            unregister_hotkeys();
        } else {
            register_hotkeys(settings_);
        }
    };
    cb.on_rebind_hotkeys = [this](const AppSettings& proposed) -> std::string {
        const std::string err = register_hotkeys(proposed);
        if (!err.empty()) {
            register_hotkeys(settings_);
            return err;
        }
        return "";
    };

    options_wnd_->show(hwnd_, settings_, std::move(cb));
    recorder_.set_excluded_windows(hwnd_, options_wnd_->hwnd());
    apply_always_on_top();
}

void MainWindow::on_button_click(int idx) {
    if (idx < 0 || idx >= BtnCount || !is_button_enabled(idx)) return;
    switch (idx) {
        case BtnRecord:  toggle_record(); break;
        case BtnPlay:    toggle_play();   break;
        case BtnImport:  do_import();     break;
        case BtnExport:  do_export();     break;
        case BtnOptions: open_options();  break;
    }
}

LRESULT CALLBACK MainWindow::wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) return self->handle_message(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT MainWindow::handle_message(UINT msg, WPARAM wParam, LPARAM lParam) {
    const float scale = static_cast<float>(dpi_) / 96.0f;

    switch (msg) {
        case WM_NCCALCSIZE:
            return custom_frame_nccalcsize(hwnd_, wParam, lParam);

        case WM_NCHITTEST:
            return custom_frame_nchittest(hwnd_, lParam, dpi_, kLogicalW, true);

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

        case WM_HOTKEY:
            if (wParam == kHotkeyRecordId) {
                toggle_record();
                return 0;
            }
            if (wParam == kHotkeyPlayId) {
                toggle_play();
                return 0;
            }
            break;

        case WM_KEYDOWN: {
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (ctrl && wParam == 'O') { do_import(); return 0; }
            if (ctrl && (wParam == 'S' || wParam == 'E')) { do_export(); return 0; }
            break;
        }

        case WM_MOUSEMOVE: {
            if (!tracking_mouse_) {
                TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd_, 0 };
                TrackMouseEvent(&tme);
                tracking_mouse_ = true;
            }
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale;
            const CaptionBtn cap = hit_caption_button(x, y, kLogicalW, true);
            const int next = (cap == CaptionBtn::None) ? hit_test_button(x, y) : -1;
            bool dirty = false;
            if (cap != hover_caption_) {
                hover_caption_ = cap;
                dirty = true;
            }
            if (next != hover_btn_) {
                hover_btn_ = next;
                const bool hand = (next >= 0 && is_button_enabled(next)) || cap != CaptionBtn::None;
                SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
                start_anim_timer();
                dirty = true;
            }
            if (dirty) InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSELEAVE:
            tracking_mouse_ = false;
            hover_btn_ = -1;
            hover_caption_ = CaptionBtn::None;
            start_anim_timer();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;

        case WM_LBUTTONDOWN: {
            SetCapture(hwnd_);
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale;
            press_caption_ = hit_caption_button(x, y, kLogicalW, true);
            press_btn_ = (press_caption_ == CaptionBtn::None) ? hit_test_button(x, y) : -1;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONUP: {
            if (GetCapture() == hwnd_) ReleaseCapture();
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale;
            const CaptionBtn cap = hit_caption_button(x, y, kLogicalW, true);
            const CaptionBtn pressedCap = press_caption_;
            press_caption_ = CaptionBtn::None;

            const int released = hit_test_button(x, y);
            const int clicked = (released == press_btn_) ? released : -1;
            press_btn_ = -1;
            InvalidateRect(hwnd_, nullptr, FALSE);

            if (pressedCap != CaptionBtn::None && cap == pressedCap) {
                if (cap == CaptionBtn::Minimize) {
                    ShowWindow(hwnd_, SW_MINIMIZE);
                } else if (cap == CaptionBtn::Close) {
                    PostMessageW(hwnd_, WM_CLOSE, 0, 0);
                }
                return 0;
            }
            if (clicked >= 0) on_button_click(clicked);
            return 0;
        }

        case WM_TIMER: {
            if (wParam == kAnimTimerId) {
                bool moving = false;
                for (int i = 0; i < BtnCount; ++i) {
                    const float target = (hover_btn_ == i && is_button_enabled(i)) ? 1.0f : 0.0f;
                    const float diff = target - hover_anim_[i];
                    if (std::fabs(diff) <= 0.01f) {
                        hover_anim_[i] = target;
                    } else {
                        hover_anim_[i] += diff * 0.28f;
                        moving = true;
                    }
                }
                if (!moving) {
                    KillTimer(hwnd_, kAnimTimerId);
                    anim_timer_running_ = false;
                }
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case kMsgRecCount:
            if (recorder_.is_recording()) {
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;

        case kMsgPlayProgress: {
            auto* p = reinterpret_cast<PlaybackProgress*>(lParam);
            if (p) {
                if (p->finished) {
                    restore_after_playback();
                }
                InvalidateRect(hwnd_, nullptr, FALSE);
                delete p;
            }
            return 0;
        }

        case WM_DESTROY: {
            if (options_wnd_ && options_wnd_->is_open()) options_wnd_->close();
            save_settings_to_disk(settings_);
            log_line("MacroWorks exiting");
            unregister_hotkeys();
            player_.stop();
            if (recorder_.is_recording()) recorder_.stop();
            if (options_wnd_) options_wnd_->close();
            KillTimer(hwnd_, kAnimTimerId);
            discard_device_resources();
            PostQuitMessage(0);
            return 0;
        }
    }

    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

} // namespace mw

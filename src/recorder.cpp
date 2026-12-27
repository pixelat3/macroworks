#include "recorder.h"

namespace mw {

std::atomic<Recorder*> Recorder::active_instance_{nullptr};

Recorder::Recorder() {
    QueryPerformanceFrequency(&qpc_freq_);
}

Recorder::~Recorder() {
    if (is_recording()) {
        stop();
    }
}

void Recorder::set_excluded_windows(HWND main_wnd, HWND options_wnd) {
    excluded_main_.store(main_wnd, std::memory_order_release);
    excluded_options_.store(options_wnd, std::memory_order_release);
}

void Recorder::set_record_mouse_movement(bool enabled) noexcept {
    record_mouse_movement_.store(enabled, std::memory_order_release);
}

void Recorder::set_excluded_hotkeys(const HotkeyBinding& record_hk, const HotkeyBinding& play_hk) {
    std::lock_guard<std::mutex> lock(config_mutex_);
    record_hk_ = record_hk;
    play_hk_ = play_hk;
}

bool Recorder::start(CountCallback on_count_changed) {
    if (is_recording()) return false;

    {
        std::lock_guard<std::mutex> lock(events_mutex_);
        events_.clear();
        events_.reserve(4096);
        for (bool& k : key_down_) k = false;
    }

    on_count_ = std::move(on_count_changed);
    event_count_.store(0, std::memory_order_relaxed);
    hook_ready_.store(false, std::memory_order_release);
    hook_ok_.store(false, std::memory_order_release);
    hook_thread_id_.store(0, std::memory_order_release);

    QueryPerformanceCounter(&start_qpc_);
    recording_.store(true, std::memory_order_release);
    active_instance_.store(this, std::memory_order_release);

    thread_ = std::thread(&Recorder::hook_thread_main, this);

    // Wait briefly for hooks to be installed on the dedicated thread
    for (int i = 0; i < 200 && !hook_ready_.load(std::memory_order_acquire); ++i) {
        Sleep(5);
    }

    if (!hook_ok_.load(std::memory_order_acquire)) {
        stop();
        return false;
    }
    return true;
}

MacroRecording Recorder::stop() {
    if (recording_.exchange(false, std::memory_order_acq_rel)) {
        const DWORD tid = hook_thread_id_.load(std::memory_order_acquire);
        if (tid != 0) {
            PostThreadMessageW(tid, WM_QUIT, 0, 0);
        }
    }

    if (thread_.joinable()) {
        thread_.join();
    }

    active_instance_.store(nullptr, std::memory_order_release);
    hook_thread_id_.store(0, std::memory_order_release);

    MacroRecording rec;
    {
        std::lock_guard<std::mutex> lock(events_mutex_);
        rec.events = std::move(events_);
        events_.clear();
    }
    return rec;
}

uint64_t Recorder::elapsed_us() const noexcept {
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    const int64_t delta = now.QuadPart - start_qpc_.QuadPart;
    if (delta <= 0 || qpc_freq_.QuadPart <= 0) return 0;
    // Compute (delta * 1'000'000) / freq without 64-bit overflow for long recordings
    const uint64_t sec = static_cast<uint64_t>(delta / qpc_freq_.QuadPart);
    const uint64_t rem = static_cast<uint64_t>(delta % qpc_freq_.QuadPart);
    return sec * 1'000'000ULL + (rem * 1'000'000ULL) / static_cast<uint64_t>(qpc_freq_.QuadPart);
}

bool Recorder::is_point_in_excluded_window(POINT pt) const noexcept {
    HWND hit = WindowFromPoint(pt);
    if (!hit) return false;
    HWND root = GetAncestor(hit, GA_ROOT);
    const HWND mainW = excluded_main_.load(std::memory_order_acquire);
    const HWND optW  = excluded_options_.load(std::memory_order_acquire);
    return (mainW && root == mainW) || (optW && root == optW);
}

bool Recorder::is_excluded_hotkey(uint32_t vk) const noexcept {
    uint32_t current_mods = 0;
    if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) current_mods |= kModCtrl;
    if ((GetAsyncKeyState(VK_MENU)    & 0x8000) != 0) current_mods |= kModAlt;
    if ((GetAsyncKeyState(VK_SHIFT)   & 0x8000) != 0) current_mods |= kModShift;

    std::lock_guard<std::mutex> lock(config_mutex_);
    if (vk == record_hk_.vk && current_mods == record_hk_.modifiers) return true;
    if (vk == play_hk_.vk   && current_mods == play_hk_.modifiers)   return true;
    return false;
}

void Recorder::push_event(const MacroEvent& ev) {
    size_t count = 0;
    {
        std::lock_guard<std::mutex> lock(events_mutex_);
        events_.push_back(ev);
        count = events_.size();
    }
    event_count_.store(count, std::memory_order_relaxed);
    if (on_count_ && (count == 1 || (count % 12) == 0 || ev.type != EventType::MouseMove)) {
        on_count_(count);
    }
}

void Recorder::hook_thread_main() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    hook_thread_id_.store(GetCurrentThreadId(), std::memory_order_release);

    // Ensure a message queue exists before signalling ready
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    HHOOK mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook_proc, hInst, 0);
    HHOOK kbdHook   = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard_hook_proc, hInst, 0);

    const bool ok = (mouseHook != nullptr && kbdHook != nullptr);
    hook_ok_.store(ok, std::memory_order_release);
    hook_ready_.store(true, std::memory_order_release);

    if (ok) {
        while (recording_.load(std::memory_order_acquire) && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (mouseHook) UnhookWindowsHookEx(mouseHook);
    if (kbdHook)   UnhookWindowsHookEx(kbdHook);
}

LRESULT CALLBACK Recorder::mouse_hook_proc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION) {
        Recorder* self = active_instance_.load(std::memory_order_acquire);
        if (self && self->recording_.load(std::memory_order_acquire)) {
            const auto* ms = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
            if (ms && (ms->flags & LLMHF_INJECTED) == 0) {
                MacroEvent ev{};
                ev.time_us = self->elapsed_us();
                ev.x = ms->pt.x;
                ev.y = ms->pt.y;

                bool capture = true;
                bool is_click_or_wheel = true;

                switch (wParam) {
                    case WM_MOUSEMOVE:
                        ev.type = EventType::MouseMove;
                        is_click_or_wheel = false;
                        if (!self->record_mouse_movement_.load(std::memory_order_acquire)) {
                            capture = false;
                        }
                        break;
                    case WM_LBUTTONDOWN:
                        ev.type = EventType::MouseLDown;
                        break;
                    case WM_LBUTTONUP:
                        ev.type = EventType::MouseLUp;
                        break;
                    case WM_RBUTTONDOWN:
                        ev.type = EventType::MouseRDown;
                        break;
                    case WM_RBUTTONUP:
                        ev.type = EventType::MouseRUp;
                        break;
                    case WM_MBUTTONDOWN:
                        ev.type = EventType::MouseMDown;
                        break;
                    case WM_MBUTTONUP:
                        ev.type = EventType::MouseMUp;
                        break;
                    case WM_XBUTTONDOWN: {
                        const WORD xb = HIWORD(ms->mouseData);
                        if (xb == XBUTTON1) ev.type = EventType::MouseX1Down;
                        else if (xb == XBUTTON2) ev.type = EventType::MouseX2Down;
                        else capture = false;
                        break;
                    }
                    case WM_XBUTTONUP: {
                        const WORD xb = HIWORD(ms->mouseData);
                        if (xb == XBUTTON1) ev.type = EventType::MouseX1Up;
                        else if (xb == XBUTTON2) ev.type = EventType::MouseX2Up;
                        else capture = false;
                        break;
                    }
                    case WM_MOUSEWHEEL:
                        ev.type = EventType::MouseWheel;
                        ev.x = static_cast<int16_t>(HIWORD(ms->mouseData));
                        ev.y = 0;
                        break;
                    case WM_MOUSEHWHEEL:
                        ev.type = EventType::MouseHWheel;
                        ev.x = static_cast<int16_t>(HIWORD(ms->mouseData));
                        ev.y = 0;
                        break;
                    default:
                        capture = false;
                        break;
                }

                if (capture && is_click_or_wheel && self->is_point_in_excluded_window(ms->pt)) {
                    capture = false;
                }

                if (capture) {
                    self->push_event(ev);
                }
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

LRESULT CALLBACK Recorder::keyboard_hook_proc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION) {
        Recorder* self = active_instance_.load(std::memory_order_acquire);
        if (self && self->recording_.load(std::memory_order_acquire)) {
            const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
            if (kb && (kb->flags & LLKHF_INJECTED) == 0 && kb->vkCode < 256) {
                const bool is_down = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
                const bool is_up   = (wParam == WM_KEYUP   || wParam == WM_SYSKEYUP);

                if ((is_down || is_up) && !self->is_excluded_hotkey(kb->vkCode)) {
                    bool should_record = true;
                    if (is_down) {
                        if (self->key_down_[kb->vkCode]) {
                            // Suppress OS key-repeat while key is held down
                            should_record = false;
                        } else {
                            self->key_down_[kb->vkCode] = true;
                        }
                    } else {
                        self->key_down_[kb->vkCode] = false;
                    }

                    if (should_record) {
                        MacroEvent ev{};
                        ev.time_us = self->elapsed_us();
                        ev.type    = is_down ? EventType::KeyDown : EventType::KeyUp;
                        ev.flags   = (kb->flags & LLKHF_EXTENDED) ? kEventFlagExtended : 0;
                        ev.vk      = static_cast<uint16_t>(kb->vkCode);
                        ev.scan    = static_cast<uint16_t>(kb->scanCode);
                        ev.x       = 0;
                        ev.y       = 0;
                        self->push_event(ev);
                    }
                }
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

} // namespace mw

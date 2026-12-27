#pragma once

#include "macro_format.h"
#include "settings.h"

#include <atomic>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
#include <windows.h>

namespace mw {

class Recorder {
public:
    using CountCallback = std::function<void(size_t event_count)>;

    Recorder();
    ~Recorder();

    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    // Register HWNDs belonging to MacroWorks so clicks inside our own windows are excluded
    void set_excluded_windows(HWND main_wnd, HWND options_wnd);

    // Update hotkeys so pressing Record/Play hotkeys is never recorded into the macro
    void set_excluded_hotkeys(const HotkeyBinding& record_hk, const HotkeyBinding& play_hk);

    // When false, WM_MOUSEMOVE events are skipped; clicks, wheel, and keyboard are still recorded.
    void set_record_mouse_movement(bool enabled) noexcept;

    // Start recording on a dedicated high-priority hook thread
    bool start(CountCallback on_count_changed = nullptr);

    // Stop recording and return the captured MacroRecording
    MacroRecording stop();

    bool is_recording() const noexcept { return recording_.load(std::memory_order_acquire); }
    size_t current_event_count() const noexcept { return event_count_.load(std::memory_order_relaxed); }

private:
    void hook_thread_main();
    bool is_point_in_excluded_window(POINT pt) const noexcept;
    bool is_excluded_hotkey(uint32_t vk) const noexcept;
    uint64_t elapsed_us() const noexcept;
    void push_event(const MacroEvent& ev);

    static LRESULT CALLBACK mouse_hook_proc(int nCode, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK keyboard_hook_proc(int nCode, WPARAM wParam, LPARAM lParam);

    static std::atomic<Recorder*> active_instance_;

    std::atomic<bool>   recording_{false};
    std::atomic<bool>   hook_ready_{false};
    std::atomic<bool>   hook_ok_{false};
    std::atomic<DWORD>  hook_thread_id_{0};
    std::atomic<size_t> event_count_{0};

    std::atomic<HWND>   excluded_main_{nullptr};
    std::atomic<HWND>   excluded_options_{nullptr};
    std::atomic<bool>   record_mouse_movement_{true};

    mutable std::mutex  config_mutex_;
    HotkeyBinding       record_hk_{ kVkF8, 0 };
    HotkeyBinding       play_hk_{ kVkF9, 0 };

    LARGE_INTEGER       qpc_freq_{};
    LARGE_INTEGER       start_qpc_{};

    std::mutex          events_mutex_;
    std::vector<MacroEvent> events_;
    bool                key_down_[256]{};
    CountCallback       on_count_;

    std::thread         thread_;
};

} // namespace mw

#include "player.h"

#include <mmsystem.h>

namespace mw {

namespace {

void send_mouse_button(DWORD flags, DWORD mouseData = 0) noexcept {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flags;
    input.mi.mouseData = mouseData;
    SendInput(1, &input, sizeof(INPUT));
}

void send_key(uint16_t vk, uint16_t scan, uint8_t ev_flags, bool key_up) noexcept {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.wScan = scan;
    DWORD flags = 0;
    if (ev_flags & kEventFlagExtended) flags |= KEYEVENTF_EXTENDEDKEY;
    if (key_up) flags |= KEYEVENTF_KEYUP;
    input.ki.dwFlags = flags;
    SendInput(1, &input, sizeof(INPUT));
}

} // namespace

Player::Player() {
    QueryPerformanceFrequency(&qpc_freq_);
}

Player::~Player() {
    stop();
}

bool Player::start(const MacroRecording& recording, const PlaybackConfig& cfg, ProgressCallback on_progress) {
    if (recording.empty()) return false;
    if (playing_.exchange(true, std::memory_order_acq_rel)) {
        return false; // Prevent overlapping playback sessions
    }

    if (thread_.joinable()) {
        thread_.join();
    }

    stop_requested_.store(false, std::memory_order_release);
    thread_ = std::thread(&Player::playback_thread_main, this, recording, cfg, std::move(on_progress));
    return true;
}

void Player::stop() {
    stop_requested_.store(true, std::memory_order_release);
    if (thread_.joinable()) {
        thread_.join();
    }
    playing_.store(false, std::memory_order_release);
}

bool Player::wait_until(int64_t target_qpc, bool precision_mode) const noexcept {
    const double ticks_per_ms = static_cast<double>(qpc_freq_.QuadPart) / 1000.0;
    const int64_t spin_threshold = static_cast<int64_t>(ticks_per_ms * 1.5);

    for (;;) {
        if (stop_requested_.load(std::memory_order_acquire)) return false;

        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const int64_t remaining = target_qpc - now.QuadPart;
        if (remaining <= 0) return true;

        if (precision_mode) {
            if (remaining > spin_threshold) {
                const double rem_ms = static_cast<double>(remaining) / ticks_per_ms;
                DWORD sleep_ms = (rem_ms > 10.0) ? 8 : 1;
                Sleep(sleep_ms);
            } else {
                YieldProcessor();
            }
        } else {
            const double rem_ms = static_cast<double>(remaining) / ticks_per_ms;
            if (rem_ms >= 2.0) {
                DWORD sleep_ms = (rem_ms > 10.0) ? 8 : static_cast<DWORD>(rem_ms - 1.0);
                if (sleep_ms < 1) sleep_ms = 1;
                Sleep(sleep_ms);
            } else {
                Sleep(0);
            }
        }
    }
}

void Player::dispatch_event(const MacroEvent& ev, HeldState& held) const noexcept {
    switch (ev.type) {
        case EventType::MouseMove:
            SetCursorPos(ev.x, ev.y);
            break;
        case EventType::MouseLDown:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_LEFTDOWN);
            held.mouse_l = true;
            break;
        case EventType::MouseLUp:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_LEFTUP);
            held.mouse_l = false;
            break;
        case EventType::MouseRDown:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_RIGHTDOWN);
            held.mouse_r = true;
            break;
        case EventType::MouseRUp:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_RIGHTUP);
            held.mouse_r = false;
            break;
        case EventType::MouseMDown:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_MIDDLEDOWN);
            held.mouse_m = true;
            break;
        case EventType::MouseMUp:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_MIDDLEUP);
            held.mouse_m = false;
            break;
        case EventType::MouseX1Down:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_XDOWN, XBUTTON1);
            held.mouse_x1 = true;
            break;
        case EventType::MouseX1Up:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_XUP, XBUTTON1);
            held.mouse_x1 = false;
            break;
        case EventType::MouseX2Down:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_XDOWN, XBUTTON2);
            held.mouse_x2 = true;
            break;
        case EventType::MouseX2Up:
            SetCursorPos(ev.x, ev.y);
            send_mouse_button(MOUSEEVENTF_XUP, XBUTTON2);
            held.mouse_x2 = false;
            break;
        case EventType::MouseWheel:
            send_mouse_button(MOUSEEVENTF_WHEEL, static_cast<DWORD>(ev.x));
            break;
        case EventType::MouseHWheel:
            send_mouse_button(MOUSEEVENTF_HWHEEL, static_cast<DWORD>(ev.x));
            break;
        case EventType::KeyDown:
            send_key(ev.vk, ev.scan, ev.flags, false);
            if (ev.vk < 256) {
                held.keys[ev.vk].down  = true;
                held.keys[ev.vk].scan  = ev.scan;
                held.keys[ev.vk].flags = ev.flags;
            }
            break;
        case EventType::KeyUp:
            send_key(ev.vk, ev.scan, ev.flags, true);
            if (ev.vk < 256) {
                held.keys[ev.vk].down = false;
            }
            break;
    }
}

void Player::release_all_held(HeldState& held) const noexcept {
    if (held.mouse_l)  { send_mouse_button(MOUSEEVENTF_LEFTUP); held.mouse_l = false; }
    if (held.mouse_r)  { send_mouse_button(MOUSEEVENTF_RIGHTUP); held.mouse_r = false; }
    if (held.mouse_m)  { send_mouse_button(MOUSEEVENTF_MIDDLEUP); held.mouse_m = false; }
    if (held.mouse_x1) { send_mouse_button(MOUSEEVENTF_XUP, XBUTTON1); held.mouse_x1 = false; }
    if (held.mouse_x2) { send_mouse_button(MOUSEEVENTF_XUP, XBUTTON2); held.mouse_x2 = false; }

    for (uint16_t vk = 0; vk < 256; ++vk) {
        if (held.keys[vk].down) {
            send_key(vk, held.keys[vk].scan, held.keys[vk].flags, true);
            held.keys[vk].down = false;
        }
    }
}

void Player::playback_thread_main(MacroRecording recording, PlaybackConfig cfg, ProgressCallback on_progress) {
    bool timer_raised = false;
    if (cfg.precision_mode) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        timer_raised = (timeBeginPeriod(1) == TIMERR_NOERROR);
    }

    const int total_loops = cfg.infinite ? 0 : (cfg.repeat_count < 1 ? 1 : cfg.repeat_count);
    const double ticks_per_us = static_cast<double>(qpc_freq_.QuadPart) / 1'000'000.0;

    HeldState held{};
    int loop_index = 0;
    bool was_stopped = false;

    while (!stop_requested_.load(std::memory_order_acquire)) {
        ++loop_index;
        if (on_progress) {
            on_progress(PlaybackProgress{ loop_index, total_loops, cfg.infinite, false, false });
        }

        LARGE_INTEGER loop_start{};
        QueryPerformanceCounter(&loop_start);

        const uint64_t base_us = recording.events.front().time_us;

        for (const MacroEvent& ev : recording.events) {
            const uint64_t rel_us = (ev.time_us >= base_us) ? (ev.time_us - base_us) : 0;
            const int64_t target_qpc = loop_start.QuadPart + static_cast<int64_t>(static_cast<double>(rel_us) * ticks_per_us);

            if (!wait_until(target_qpc, cfg.precision_mode)) {
                was_stopped = true;
                break;
            }
            dispatch_event(ev, held);
        }

        release_all_held(held);

        if (was_stopped || stop_requested_.load(std::memory_order_acquire)) {
            was_stopped = true;
            break;
        }

        if (!cfg.infinite && loop_index >= total_loops) {
            break;
        }
    }

    if (timer_raised) {
        timeEndPeriod(1);
    }

    playing_.store(false, std::memory_order_release);

    if (on_progress) {
        on_progress(PlaybackProgress{ loop_index, total_loops, cfg.infinite, true, was_stopped });
    }
}

} // namespace mw

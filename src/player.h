#pragma once

#include "macro_format.h"

#include <atomic>
#include <functional>
#include <thread>
#include <windows.h>

namespace mw {

struct PlaybackConfig {
    int  repeat_count   = 10;
    bool infinite       = false;
    bool precision_mode = false;
};

struct PlaybackProgress {
    int  current_loop = 0; // 1-based
    int  total_loops  = 0; // 0 when infinite
    bool infinite     = false;
    bool finished     = false;
    bool stopped      = false;
};

class Player {
public:
    using ProgressCallback = std::function<void(const PlaybackProgress&)>;

    Player();
    ~Player();

    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    bool start(const MacroRecording& recording, const PlaybackConfig& cfg, ProgressCallback on_progress = nullptr);
    void stop();

    bool is_playing() const noexcept { return playing_.load(std::memory_order_acquire); }

private:
    struct HeldState {
        bool mouse_l  = false;
        bool mouse_r  = false;
        bool mouse_m  = false;
        bool mouse_x1 = false;
        bool mouse_x2 = false;
        struct KeyInfo {
            bool     down = false;
            uint16_t scan = 0;
            uint8_t  flags = 0;
        };
        KeyInfo keys[256]{};
    };

    void playback_thread_main(MacroRecording recording, PlaybackConfig cfg, ProgressCallback on_progress);
    bool wait_until(int64_t target_qpc, bool precision_mode) const noexcept;
    void dispatch_event(const MacroEvent& ev, HeldState& held) const noexcept;
    void release_all_held(HeldState& held) const noexcept;

    LARGE_INTEGER      qpc_freq_{};
    std::atomic<bool>  playing_{false};
    std::atomic<bool>  stop_requested_{false};
    std::thread        thread_;
};

} // namespace mw

#pragma once

#include "macro_format.h"
#include <string>
#include <windows.h>

namespace mw {

struct IoResult {
    bool         ok = false;
    bool         cancelled = false;
    std::wstring path;
    std::string  error;
    bool         was_compressed = false;
    size_t       bytes_written = 0;
};

IoResult import_macro_dialog(HWND owner, MacroRecording& out_recording);
IoResult export_macro_dialog(HWND owner, const MacroRecording& recording, bool compress_zstd);

} // namespace mw

#include "logger.h"
#include "data_folder.h"

#include <windows.h>

#include <mutex>

namespace mw {

namespace {

std::mutex g_log_mutex;

std::string timestamp_prefix() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[40];
    wsprintfA(buf, "%04u-%02u-%02u %02u:%02u:%02u ",
              st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

} // namespace

void logger_reopen() {
    // Each write opens the current log path, so changing folders needs no handle.
}

void log_line(const std::string& message) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    const std::wstring path = log_file_path();
    if (path.empty()) return;

    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;

    std::string line = timestamp_prefix() + message + "\r\n";
    DWORD written = 0;
    WriteFile(h, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    FlushFileBuffers(h);
    CloseHandle(h);
}

} // namespace mw

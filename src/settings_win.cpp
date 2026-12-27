#include "settings_win.h"
#include "data_folder.h"
#include "logger.h"

#include <windows.h>
#include <vector>

namespace mw {

std::wstring get_settings_file_path() {
    return settings_file_path();
}

AppSettings load_settings_from_disk() {
    const std::wstring path = get_settings_file_path();
    HANDLE hFile = CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        return AppSettings{};
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > 1024 * 1024) {
        CloseHandle(hFile);
        return AppSettings{};
    }

    std::string content(static_cast<size_t>(fileSize.QuadPart), '\0');
    DWORD bytesRead = 0;
    const BOOL ok = ReadFile(hFile, content.data(), static_cast<DWORD>(content.size()), &bytesRead, nullptr);
    CloseHandle(hFile);

    if (!ok) return AppSettings{};
    content.resize(bytesRead);
    return deserialize_settings_ini(content);
}

bool save_settings_to_disk(const AppSettings& settings) {
    const std::wstring path = get_settings_file_path();
    const std::string ini = serialize_settings_ini(settings);

    // Atomic-ish write via temp file next to settings.ini
    const std::wstring tmpPath = path + L".tmp";
    HANDLE hFile = CreateFileW(
        tmpPath.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        // Fallback direct write
        hFile = CreateFileW(
            path.c_str(), GENERIC_WRITE, 0, nullptr,
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
        );
        if (hFile == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const BOOL ok = WriteFile(hFile, ini.data(), static_cast<DWORD>(ini.size()), &written, nullptr);
        FlushFileBuffers(hFile);
        CloseHandle(hFile);
        return ok && written == ini.size();
    }

    DWORD written = 0;
    const BOOL ok = WriteFile(hFile, ini.data(), static_cast<DWORD>(ini.size()), &written, nullptr);
    FlushFileBuffers(hFile);
    CloseHandle(hFile);
    if (!ok || written != ini.size()) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }

    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

} // namespace mw

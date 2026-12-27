#include "macro_io.h"

#include <commdlg.h>
#include <vector>

namespace mw {

IoResult import_macro_dialog(HWND owner, MacroRecording& out_recording) {
    IoResult res;
    wchar_t fileBuf[MAX_PATH * 4] = {};

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = owner;
    ofn.lpstrFilter = L"MacroWorks Recordings (*.mwr)\0*.mwr\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile   = fileBuf;
    ofn.nMaxFile    = static_cast<DWORD>(sizeof(fileBuf) / sizeof(wchar_t));
    ofn.lpstrTitle  = L"Import MacroWorks Recording";
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;

    if (!GetOpenFileNameW(&ofn)) {
        res.cancelled = true;
        return res;
    }

    res.path = fileBuf;
    HANDLE hFile = CreateFileW(
        fileBuf, GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        res.error = "Unable to open selected file.";
        return res;
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart <= 0) {
        CloseHandle(hFile);
        res.error = "Selected file is empty or unreadable.";
        return res;
    }

    constexpr LONGLONG kMaxFileBytes = 512LL * 1024 * 1024; // 512 MB cap
    if (fileSize.QuadPart > kMaxFileBytes) {
        CloseHandle(hFile);
        res.error = "Selected file exceeds the 512 MB safety limit.";
        return res;
    }

    std::vector<uint8_t> data(static_cast<size_t>(fileSize.QuadPart));
    size_t totalRead = 0;
    while (totalRead < data.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(data.size() - totalRead, 16 * 1024 * 1024));
        DWORD got = 0;
        if (!ReadFile(hFile, data.data() + totalRead, chunk, &got, nullptr) || got == 0) {
            CloseHandle(hFile);
            res.error = "Failed while reading the recording file.";
            return res;
        }
        totalRead += got;
    }
    CloseHandle(hFile);

    DeserializeResult dec = deserialize_macro(data);
    if (!dec.ok) {
        res.error = dec.error;
        return res;
    }

    out_recording = std::move(dec.recording);
    res.was_compressed = dec.was_compressed;
    res.ok = true;
    return res;
}

IoResult export_macro_dialog(HWND owner, const MacroRecording& recording, bool compress_zstd) {
    IoResult res;
    if (recording.empty()) {
        res.error = "There is no recording to export.";
        return res;
    }

    wchar_t fileBuf[MAX_PATH * 4] = L"macro.mwr";

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = owner;
    ofn.lpstrFilter = L"MacroWorks Recordings (*.mwr)\0*.mwr\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile   = fileBuf;
    ofn.nMaxFile    = static_cast<DWORD>(sizeof(fileBuf) / sizeof(wchar_t));
    ofn.lpstrDefExt = L"mwr";
    ofn.lpstrTitle  = compress_zstd ? L"Export Macro (Zstandard Compressed)" : L"Export Macro";
    ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) {
        res.cancelled = true;
        return res;
    }

    res.path = fileBuf;
    SerializeResult ser = serialize_macro(recording, compress_zstd);
    if (!ser.ok) {
        res.error = ser.error;
        return res;
    }

    HANDLE hFile = CreateFileW(
        fileBuf, GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        res.error = "Unable to create output file.";
        return res;
    }

    size_t totalWritten = 0;
    while (totalWritten < ser.bytes.size()) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(ser.bytes.size() - totalWritten, 16 * 1024 * 1024));
        DWORD put = 0;
        if (!WriteFile(hFile, ser.bytes.data() + totalWritten, chunk, &put, nullptr) || put != chunk) {
            CloseHandle(hFile);
            res.error = "Failed while writing the recording file.";
            return res;
        }
        totalWritten += put;
    }
    CloseHandle(hFile);

    res.bytes_written = ser.bytes.size();
    res.was_compressed = compress_zstd;
    res.ok = true;
    return res;
}

} // namespace mw

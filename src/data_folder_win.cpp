#include "data_folder.h"
#include "logger.h"

#include <shlobj.h>
#include <shobjidl.h>
#include <windows.h>

#include <vector>

namespace mw {

namespace {

std::wstring g_data_folder;

std::wstring known_folder(REFKNOWNFOLDERID id, int csidl) {
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)) && path) {
        std::wstring out(path);
        CoTaskMemFree(path);
        return out;
    }
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, csidl, nullptr, SHGFP_TYPE_CURRENT, buf))) {
        return buf;
    }
    return {};
}

std::wstring join_path(const std::wstring& dir, const wchar_t* leaf) {
    if (dir.empty()) return leaf;
    if (dir.back() == L'\\' || dir.back() == L'/') return dir + leaf;
    return dir + L"\\" + leaf;
}

bool directory_exists(const std::wstring& path) {
    const DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

bool ensure_directory(const std::wstring& path) {
    if (path.empty()) return false;
    if (directory_exists(path)) return true;

    // Create parents recursively.
    std::wstring current;
    for (size_t i = 0; i < path.size(); ++i) {
        current.push_back(path[i]);
        const bool sep = path[i] == L'\\' || path[i] == L'/';
        const bool last = i + 1 == path.size();
        if ((sep || last) && current.size() > 3) {
            std::wstring part = current;
            while (!part.empty() && (part.back() == L'\\' || part.back() == L'/')) part.pop_back();
            if (part.size() > 2 && !directory_exists(part)) {
                CreateDirectoryW(part.c_str(), nullptr);
            }
        }
    }
    return directory_exists(path);
}

bool drive_available(const std::wstring& path) {
    if (path.size() >= 2 && path[1] == L':') {
        wchar_t root[4] = { path[0], L':', L'\\', L'\0' };
        const UINT type = GetDriveTypeW(root);
        return type != DRIVE_NO_ROOT_DIR && type != DRIVE_UNKNOWN;
    }
    return true;
}

std::string wide_to_utf8(const std::wstring& s) {
    if (s.empty()) return {};
    const int len = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    const int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::wstring desktop_default_folder() {
    const std::wstring desktop = known_folder(FOLDERID_Desktop, CSIDL_DESKTOPDIRECTORY);
    return join_path(desktop, L"MacroWorks");
}

std::wstring pointer_file_path() {
    const std::wstring local = known_folder(FOLDERID_LocalAppData, CSIDL_LOCAL_APPDATA);
    const std::wstring dir = join_path(local, L"MacroWorks");
    ensure_directory(dir);
    return join_path(dir, L"data_dir.txt");
}

std::string read_file_utf8(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart <= 0 || size.QuadPart > 64 * 1024) {
        CloseHandle(h);
        return {};
    }
    std::string content(static_cast<size_t>(size.QuadPart), '\0');
    DWORD got = 0;
    const BOOL ok = ReadFile(h, content.data(), static_cast<DWORD>(content.size()), &got, nullptr);
    CloseHandle(h);
    if (!ok) return {};
    content.resize(got);
    return content;
}

bool write_file_utf8(const std::wstring& path, const std::string& content) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(h, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
    FlushFileBuffers(h);
    CloseHandle(h);
    return ok && written == content.size();
}

bool write_pointer(const std::wstring& folder) {
    std::string text = wide_to_utf8(folder);
    text.push_back('\n');
    return write_file_utf8(pointer_file_path(), text);
}

void copy_if_present(const std::wstring& from, const std::wstring& to) {
    if (from == to) return;
    if (GetFileAttributesW(from.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    CopyFileW(from.c_str(), to.c_str(), FALSE);
}

} // namespace

std::wstring data_folder() {
    return g_data_folder;
}

std::wstring settings_file_path() {
    return join_path(g_data_folder, L"settings.ini");
}

std::wstring log_file_path() {
    return join_path(g_data_folder, L"macroworks.log");
}

bool initialize_data_folder() {
    const std::wstring fallback = desktop_default_folder();
    std::wstring chosen = fallback;

    const std::string pointer = read_file_utf8(pointer_file_path());
    if (data_dir_pointer_is_usable(pointer)) {
        const std::wstring saved = utf8_to_wide(trim_data_dir_pointer(pointer));
        if (drive_available(saved) && ensure_directory(saved)) {
            chosen = saved;
        }
    }

    if (!ensure_directory(chosen)) {
        chosen = fallback;
        ensure_directory(chosen);
    }

    g_data_folder = chosen;
    write_pointer(g_data_folder);
    return !g_data_folder.empty() && directory_exists(g_data_folder);
}

bool change_data_folder(const std::wstring& new_folder, std::string& error) {
    if (new_folder.empty()) {
        error = "No folder was selected.";
        return false;
    }
    if (!drive_available(new_folder)) {
        error = "That drive is not available.";
        return false;
    }
    if (!ensure_directory(new_folder)) {
        error = "Could not create the selected folder.";
        return false;
    }

    const std::wstring old = g_data_folder;
    copy_if_present(join_path(old, L"settings.ini"), join_path(new_folder, L"settings.ini"));
    copy_if_present(join_path(old, L"macroworks.log"), join_path(new_folder, L"macroworks.log"));

    g_data_folder = new_folder;
    if (!write_pointer(g_data_folder)) {
        error = "Could not save the data folder location.";
        return false;
    }
    logger_reopen();
    log_line("Data folder changed to " + wide_to_utf8(g_data_folder));
    return true;
}

void migrate_legacy_settings_beside_exe() {
    const std::wstring dest = settings_file_path();
    if (dest.empty()) return;
    if (GetFileAttributesW(dest.c_str()) != INVALID_FILE_ATTRIBUTES) return;

    wchar_t exe[MAX_PATH * 4] = {};
    const DWORD len = GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(sizeof(exe) / sizeof(exe[0])));
    if (len == 0 || len >= sizeof(exe) / sizeof(exe[0])) return;
    std::wstring dir(exe, len);
    const size_t slash = dir.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return;
    dir.resize(slash + 1);
    const std::wstring legacy = dir + L"settings.ini";
    if (legacy == dest) return;
    if (GetFileAttributesW(legacy.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    CopyFileW(legacy.c_str(), dest.c_str(), TRUE);
}

bool pick_data_folder(void* owner_hwnd, std::wstring& out_folder) {
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&dialog));
    if (FAILED(hr) || !dialog) return false;

    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dialog->SetTitle(L"Choose MacroWorks Data Folder");

    hr = dialog->Show(static_cast<HWND>(owner_hwnd));
    if (FAILED(hr)) {
        dialog->Release();
        return false;
    }

    IShellItem* item = nullptr;
    hr = dialog->GetResult(&item);
    dialog->Release();
    if (FAILED(hr) || !item) return false;

    PWSTR path = nullptr;
    hr = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
    item->Release();
    if (FAILED(hr) || !path) return false;
    out_folder = path;
    CoTaskMemFree(path);
    return !out_folder.empty();
}

} // namespace mw

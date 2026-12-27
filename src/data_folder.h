#pragma once

#include <string>

namespace mw {

// Pure helpers (unit-testable without Windows).
std::string trim_data_dir_pointer(const std::string& text);
bool data_dir_pointer_is_usable(const std::string& text);

#ifdef _WIN32
std::wstring data_folder();
std::wstring settings_file_path();
std::wstring log_file_path();

// Resolve pointer file, create the folder, fall back to Desktop\MacroWorks.
bool initialize_data_folder();
// If the data folder has no settings.ini yet, copy one left beside the executable.
void migrate_legacy_settings_beside_exe();

// Switch data folder, migrate settings.ini and macroworks.log, persist pointer.
bool change_data_folder(const std::wstring& new_folder, std::string& error);

bool pick_data_folder(void* owner_hwnd, std::wstring& out_folder);
#endif

} // namespace mw

#pragma once

#include "settings.h"
#include <string>

namespace mw {

std::wstring get_settings_file_path();
AppSettings load_settings_from_disk();
bool save_settings_to_disk(const AppSettings& settings);

} // namespace mw

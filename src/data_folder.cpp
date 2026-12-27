#include "data_folder.h"

#include <algorithm>
#include <cctype>

namespace mw {

std::string trim_data_dir_pointer(const std::string& text) {
    size_t start = 0;
    // Skip UTF-8 BOM if present.
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        start = 3;
    }
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) ++start;
    size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    std::string out = text.substr(start, end - start);
    // Only the first line is the path.
    const size_t nl = out.find_first_of("\r\n");
    if (nl != std::string::npos) out.resize(nl);
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
    return out;
}

bool data_dir_pointer_is_usable(const std::string& text) {
    const std::string path = trim_data_dir_pointer(text);
    if (path.empty()) return false;
    if (path.find('\0') != std::string::npos) return false;
    // Require an absolute Windows path: drive letter or UNC.
    const bool drive = path.size() >= 3 &&
        std::isalpha(static_cast<unsigned char>(path[0])) &&
        path[1] == ':' &&
        (path[2] == '\\' || path[2] == '/');
    const bool unc = path.size() >= 2 && path[0] == '\\' && path[1] == '\\';
    return drive || unc;
}

} // namespace mw

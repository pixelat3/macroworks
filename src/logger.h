#pragma once

#include <string>

namespace mw {

void logger_reopen();
void log_line(const std::string& message);

} // namespace mw

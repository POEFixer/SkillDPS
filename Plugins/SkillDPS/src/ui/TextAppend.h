// One formatted line appended to a text (the debug dump). No ImGui, no SDK: covered by tests/.
#pragma once

#include <sal.h>

#include <cstdarg>
#include <cstdio>
#include <string>

namespace SkillDPSUi {

// printf plus a newline, as long as the text needs: a skill's raw stats alone can be tens of
// kilobytes, and their end holds the highest stat ids.
inline void AppendLine(std::string& text, _In_z_ _Printf_format_string_ const char* format, ...) {
    va_list args;
    va_start(args, format);
    va_list measured;
    va_copy(measured, args);
    const int length = std::vsnprintf(nullptr, 0, format, measured);
    va_end(measured);
    if (length > 0) {
        const size_t at = text.size();
        text.resize(at + static_cast<size_t>(length) + 1);   // room for the terminator vsnprintf writes
        std::vsnprintf(text.data() + at, static_cast<size_t>(length) + 1, format, args);
        text.resize(at + static_cast<size_t>(length));
    }
    va_end(args);
    text += '\n';
}

} // namespace SkillDPSUi

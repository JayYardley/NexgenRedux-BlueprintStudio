#pragma once

#include "platform/platform.h"

#include <string>

namespace nx
{
    // Makes the engine's own font (.sfn) from a TrueType, OpenType or WOFF file with the cook tool's converter.
    // Both are paths as the platform takes them. Desktop Studio only.
    bool blueprintConvertFont(Platform& platform, const std::string& from, const std::string& to, std::string& error);
}

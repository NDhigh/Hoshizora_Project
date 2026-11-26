#pragma once
#include "protocol.h"
#include <string_view>

namespace rgb {
// Imports a draft only. It never opens the hub, changes OEM files or applies lighting.
bool ImportMoonSettings(MoonSettings& out, MoonStatus& status, std::wstring& message,MoonExtended* extra=nullptr);
// Pure parser used by the file importer and schema/regression tests.
bool ParseMoonSettings(std::string_view memoryJson, std::string_view configJson,
                       MoonSettings& out, std::wstring& message,MoonExtended* extra=nullptr);
}

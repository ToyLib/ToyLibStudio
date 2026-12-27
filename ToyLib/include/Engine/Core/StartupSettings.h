#pragma once
#include <string>

namespace toy {
struct StartupSettings
{
    std::string backend, language, theme;
    bool developer = false;
    bool editorWindow = false;
};

// Read-only lookup for the launcher and tool contexts, before Application initialization.
StartupSettings ReadStartupSettings();
}

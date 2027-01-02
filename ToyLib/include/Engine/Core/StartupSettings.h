#pragma once
#include <string>

namespace toy {
struct StartupSettings
{
    std::string backend, language, theme;
    bool developer{};
    bool editorWindow{};
#ifdef __APPLE__
    std::string sourceEditor{"Xcode"};
#else
    std::string sourceEditor{"VS Code"};
#endif
};

// Read-only lookup for the launcher and tool contexts, before Application initialization.
StartupSettings ReadStartupSettings();
}

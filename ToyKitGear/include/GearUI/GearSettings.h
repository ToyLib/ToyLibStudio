#pragma once
#include "GearUI/Text.h"
#include <filesystem>

namespace toy::kit::gear {
class GearSettings
{
public:
    explicit GearSettings(std::filesystem::path file);
    static GearSettings& User();
    bool Load();
    bool Save(Language language);
    const std::string& Error() const { return error; }
private:
    std::filesystem::path file;
    std::string error;
};
}

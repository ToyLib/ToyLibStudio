#pragma once
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace toy::kit {
inline void WriteText(const std::filesystem::path& file, const std::string& source, bool replace)
{
    std::filesystem::create_directories(file.parent_path());
    auto output = file;
    if (replace)
    {
        output += ".tmp";
    }
#ifdef _WIN32
    auto* stream = _wfopen(output.c_str(), L"wbx");
#else
    auto* stream = std::fopen(output.c_str(), "wbx");
#endif
    if (!stream)
    {
        throw std::runtime_error("Cannot create file. Check the name and permissions.");
    }
    const bool written = std::fwrite(source.data(), 1, source.size(), stream) == source.size();
    std::error_code ec;
    if (std::fclose(stream) == 0 && written)
    {
        if (!replace)
        {
            return;
        }
        std::filesystem::rename(output, file, ec);
        if (!ec)
        {
            return;
        }
    }
    std::filesystem::remove(output, ec);
    throw std::runtime_error("Cannot save " + file.string());
}

} // namespace toy::kit

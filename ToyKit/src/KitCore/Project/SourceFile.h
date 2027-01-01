#pragma once
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace toy::kit::detail {
inline std::string ReadSourceFile(const std::filesystem::path& path)
{
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)))
    {
        throw std::runtime_error("Invalid file: " + path.string());
    }
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot read " + path.string());
    }
    return {std::istreambuf_iterator<char>(input), {}};
}
}

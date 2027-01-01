#pragma once
#include <filesystem>
#include <optional>
#include <string>

namespace toy::kit {
std::string ReadJsonSource(const std::filesystem::path& file);

// source は読み込み時の原文。新規なら nullopt。成功したときだけ更新する。
void SaveJsonDocument(const std::filesystem::path& file, std::optional<std::string>& source,
                      std::string output, bool changed);
}

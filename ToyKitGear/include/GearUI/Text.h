#pragma once

#include <string>
#include <string_view>
#include <unordered_map>

//=============================================================================
// 画面の表示言語
//  コードには英語を書き、日本語は TextJa.inc の対訳表から引く。
//  対訳が無い文字列は英語のまま表示する。
//=============================================================================
namespace toy::kit::gear
{

enum class Language { Japanese, English };

inline Language gLanguage = Language::Japanese;

// 画面を作る前に一度だけ設定する。
inline void SetLanguage(Language language) { gLanguage = language; }
inline Language GetLanguage() { return gLanguage; }

// 表示する文章。"Stop##Footstep" の ## 以降は区別用なので表示しない。
inline const char* Tr(const char* english)
{
    static const std::unordered_map<std::string_view, const char*> japanese{
#include "GearUI/TextJa.inc"
    };
    static std::unordered_map<std::string, std::string> shown[2];
    auto& cache = shown[static_cast<int>(gLanguage)];
    if (const auto it = cache.find(english); it != cache.end())
    {
        return it->second.c_str();
    }
    std::string text;
    if (const auto it = japanese.find(english); gLanguage == Language::Japanese && it != japanese.end())
    {
        text = it->second;
    }
    else
    {
        text = std::string_view(english).substr(0, std::string_view(english).find("##"));
    }
    return cache.emplace(english, std::move(text)).first->second.c_str();
}

// 部品のラベル。ImGui の ID は英語で固定し、言語を切り替えても変わらないようにする。
inline const char* Label(const char* english)
{
    static std::unordered_map<std::string, std::string> labels[2];
    auto& cache = labels[static_cast<int>(gLanguage)];
    if (const auto it = cache.find(english); it != cache.end())
    {
        return it->second.c_str();
    }
    return cache.emplace(english, std::string(Tr(english)) + "###" + english).first->second.c_str();
}

// Combo に渡す "A\0B\0" 形式の一覧を、項目ごとに訳す。
inline const char* Items(const char* english)
{
    static std::unordered_map<const char*, std::string> lists[2];
    auto& list = lists[static_cast<int>(gLanguage)][english];
    if (list.empty())
    {
        for (const char* item = english; *item; item += std::string_view(item).size() + 1)
        {
            list += Tr(item);
            list += '\0';
        }
    }
    return list.c_str();
}

} // namespace toy::kit::gear

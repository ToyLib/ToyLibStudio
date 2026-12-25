#pragma once

#include <string>
#include <algorithm>
#include <charconv>
#include <string_view>
#include <vector>
#include <utility>

namespace toy::kit::gear {

// テキスト編集と構文検査は ImGui と Lua に任せ、ここでは色と行の範囲だけを求める。
struct LuaSource
{
    enum class Kind { Plain, Keyword, Literal, Number, String, Comment, Function, Self };
    struct Span { size_t begin, end; Kind kind; bool continuation = false; bool closed = false; };
    struct Line { size_t offset; std::vector<Span> spans; };
    std::vector<Line> lines;
    std::string error;
    int errorLine = 0;

    void SetDiagnostic(std::string message)
    {
        error = std::move(message);
        errorLine = 0;
        if (error.starts_with("script:"))
        {
            std::from_chars(error.data() + 7, error.data() + error.size(), errorLine);
        }
    }

    // Lua のソースを走査し、文字列やコメントの内側を通常のキーワードと区別して色分けする。
    void Highlight(std::string_view text)
    {
        lines.clear();
        lines.push_back({0, {}});
        const auto at = [&](size_t i) { return i < text.size() ? text[i] : '\0'; };
        const auto letter = [](char c) { return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
        const auto digit = [](char c) { return c >= '0' && c <= '9'; };
        size_t i = 0;
        while (i < text.size())
        {
            size_t start = i;
            const char first = text[i++];
            Kind kind = Kind::Plain;
            bool closed = false;
            if (letter(first))
            {
                while (letter(at(i)) || digit(at(i)))
                {
                    ++i;
                }
                const auto word = text.substr(start, i - start);
                static constexpr std::string_view keywords[] = {
                    "and","break","do","else","elseif","end","for","function","global","goto",
                    "if","in","local","not","or","repeat","return","then","until","while"
                };
                if (std::ranges::find(keywords, word) != std::end(keywords))
                {
                    kind = Kind::Keyword;
                }
                else if (word == "true" || word == "false" || word == "nil")
                {
                    kind = Kind::Literal;
                }
                else if (word == "self")
                {
                    kind = Kind::Self;
                }
                else if (at(i) == '(')
                {
                    kind = Kind::Function;
                }
            }
            else if (digit(first) || (first == '.' && digit(at(i))))
            {
                kind = Kind::Number;
                const bool hex = first == '0' && (at(i) == 'x' || at(i) == 'X');
                if (hex)
                {
                    ++i;
                }
                const auto digits = [&] {
                    while (digit(at(i)) || (hex && ((at(i) >= 'a' && at(i) <= 'f') ||
                                                     (at(i) >= 'A' && at(i) <= 'F'))))
                    {
                        ++i;
                    }
                };
                digits();
                if (first != '.' && at(i) == '.' && at(i + 1) != '.')
                {
                    ++i;
                    digits();
                }
                if (at(i) == (hex ? 'p' : 'e') || at(i) == (hex ? 'P' : 'E'))
                {
                    ++i;
                    if (at(i) == '-' || at(i) == '+')
                    {
                        ++i;
                    }
                    digits();
                }
            }
            else if (first == '\'' || first == '"')
            {
                kind = Kind::String;
                while (i < text.size() && at(i) != '\n')
                {
                    const char c = text[i++];
                    if (c == first)
                    {
                        closed = true;
                        break;
                    }
                    if (c == '\\' && i < text.size())
                    {
                        ++i;
                    }
                }
            }
            else if (first == '[' || (first == '-' && at(i) == '-'))
            {
                const bool comment = first == '-';
                const size_t open = comment ? ++i : start;
                if (comment)
                {
                    kind = Kind::Comment;
                }
                size_t next = open + 1;
                while (at(next) == '=')
                {
                    ++next;
                }
                if (at(open) == '[' && at(next) == '[')
                {
                    if (!comment)
                    {
                        kind = Kind::String;
                    }
                    const auto close = "]" + std::string(next - open - 1, '=') + "]";
                    const auto end = text.find(close, next + 1);
                    closed = end != text.npos;
                    i = end == text.npos ? text.size() : end + close.size();
                }
                else if (comment)
                {
                    i = std::min(text.size(), text.find('\n', i));
                }
            }

            // 複数行コメントと長い文字列も表示行単位で切り出す。
            const auto tokenStart = start;
            for (size_t j = start; j <= i; ++j)
            {
                if (j < i && text[j] != '\n')
                {
                    continue;
                }
                auto& spans = lines.back().spans;
                if (j > start || (start != tokenStart && (kind == Kind::String || kind == Kind::Comment)))
                {
                    if (kind != Kind::String && kind != Kind::Comment && !spans.empty() && spans.back().kind == kind)
                    {
                        spans.back().end = j;
                    }
                    else
                    {
                        spans.push_back({start, j, kind, start != tokenStart, closed && j == i});
                    }
                }
                if (j < i)
                {
                    lines.push_back({j + 1, {}});
                }
                start = j + 1;
            }
        }
    }
};

} // namespace toy::kit::gear

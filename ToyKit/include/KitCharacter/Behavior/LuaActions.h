#pragma once
#include "Utils/LuaTokens.h"
#include <stdexcept>

namespace toy::kit {
struct ActionLiteral
{
    size_t begin, end;
    int line;
    bool closed;
};

struct ActionUsage
{
    std::vector<ActionLiteral> literals;
    std::vector<size_t> contextColons;

    bool ContextMethod(std::string_view text, size_t start) const
    {
        auto prefix = text.substr(0,start);
        auto colon = prefix.find_last_not_of(" \t\r\n\v\f");
        return colon != prefix.npos && std::binary_search(contextColons.begin(),contextColons.end(),colon);
    }

    std::vector<std::string> ids;
    std::vector<std::string> slots;
    std::vector<std::string> signalSlots;
    std::vector<int> dynamicSlotLines;
    std::vector<int> dynamicLines;
    bool annotated{};

    void ValidateSlots(const auto& spec, const std::string& id) const
    {
        for (const auto& slot : slots)
        {
            if (!spec.actionSlots.contains(slot))
            {
                throw std::invalid_argument(id + ": unknown Action slot " + slot);
            }
        }
        for (const auto& slot : signalSlots)
        {
            if (!spec.signalSlots.contains(slot))
            {
                throw std::invalid_argument(id + ": unknown Signal slot " + slot);
            }
        }
        if (!dynamicSlotLines.empty())
        {
            throw std::invalid_argument(id + ": use a literal slot name");
        }
    }

    void Include(std::string_view id)
    {
        if (std::ranges::find(ids, id) == ids.end())
        {
            ids.emplace_back(id);
        }
    }
};

// Keep incomplete literals for completion. Only a complete first argument is a dependency.
inline ActionUsage ScanActions(std::string_view text, const toy::lua::LuaTokens& source)
{
    ActionUsage result;
    enum class Stage { Code, Context, Colon, Request, Argument, Delimiter };
    Stage stage = Stage::Code;
    int line = 0, call = 0;
    ActionLiteral literal{};
    bool slot{};
    bool signal{};
    char previous = 0;
    auto identifier = [](char c) {
        return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    };
    for (const auto& row : source.lines)
    {
        ++line;
        for (const auto& span : row.spans)
        {
            auto part = text.substr(span.begin, span.end - span.begin);
            if (span.kind == toy::lua::LuaTokens::Kind::Comment)
            {
                constexpr std::string_view prefix = "-- @action ";
                if (!span.continuation && part.starts_with(prefix))
                {
                    auto id = part.substr(prefix.size());
                    id = id.substr(0, id.find_first_of(" \t\r"));
                    if (!id.empty())
                    {
                        result.Include(id);
                        result.annotated = true;
                    }
                }
                continue;
            }
            const bool string = span.kind == toy::lua::LuaTokens::Kind::String;
            for (size_t i = 0; i < part.size(); ++i)
            {
                const char c = part[i];
                if (!string && std::string_view(" \t\r\v\f").find(c) != text.npos)
                {
                    continue;
                }
                const char before = previous;
                previous = c;
                if (stage == Stage::Delimiter)
                {
                    if (!string && (c == ',' || c == ')'))
                    {
                        const auto value = text.substr(literal.begin, literal.end - literal.begin);
                        if (slot)
                        {
                            auto& names = signal ? result.signalSlots : result.slots;
                            if (std::ranges::find(names, value) == names.end())
                            {
                                names.emplace_back(value);
                            }
                        }
                        else
                        {
                            result.literals.push_back(literal);
                            result.Include(value);
                        }
                    }
                    else
                    {
                        (slot ? result.dynamicSlotLines : result.dynamicLines).push_back(call);
                    }
                }
                if (stage == Stage::Argument)
                {
                    if (string && !span.continuation && (c == '"' || c == '\'') && part.find('\\') == part.npos)
                    {
                        const bool closed = part.size() > 1 && part.back() == c;
                        literal = {span.begin + 1, span.end - size_t(closed), line, closed};
                        if (!closed && !slot)
                        {
                            result.literals.push_back(literal);
                        }
                        stage = closed ? Stage::Delimiter : Stage::Code;
                        break;
                    }
                    (slot ? result.dynamicSlotLines : result.dynamicLines).push_back(call);
                }
                if (string)
                {
                    stage = Stage::Code;
                    break;
                }
                if (stage == Stage::Colon &&
                    (part.substr(i).starts_with("request") || part.substr(i).starts_with("emitSignalSlot")))
                {
                    signal = part.substr(i).starts_with("emitSignalSlot");
                    slot = signal || part.substr(i).starts_with("requestSlot");
                    i += std::string_view(signal ? "emitSignalSlot" : slot ? "requestSlot" : "request").size() - 1;
                    stage = Stage::Request;
                }
                else if (stage == Stage::Request && c == '(')
                {
                    stage = Stage::Argument;
                }
                else if (c == 'c' && before != '.' && before != ':' &&
                         part.substr(i).starts_with("ctx") &&
                         (i == 0 || !identifier(part[i-1])) &&
                         (i+3 == part.size() || !identifier(part[i+3])))
                {
                    i += 2;
                    previous = 'x';
                    stage = Stage::Context;
                }
                else if (c == ':' && stage == Stage::Context)
                {
                    result.contextColons.push_back(span.begin+i);
                    stage = Stage::Colon;
                    call = line;
                }
                else
                {
                    stage = Stage::Code;
                }
            }
        }
    }
    if (!slot && stage == Stage::Delimiter)
    {
        result.literals.push_back(literal);
    }
    return result;
}

inline ActionUsage ScanActions(std::string_view text)
{
    toy::lua::LuaTokens source;
    source.Highlight(text);
    return ScanActions(text, source);
}

}

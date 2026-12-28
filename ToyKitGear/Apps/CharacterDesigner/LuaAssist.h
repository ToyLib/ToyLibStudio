#pragma once
#include "GearUI/LuaSource.h"
#include "KitCharacter/Behavior/CharacterBehavior.h"

namespace character_designer {
inline std::string_view ActionArguments(const toy::kit::runtime::ActionSpec& spec)
{
    if (spec.requiresInput)
    {
        return ", input";
    }
    if (spec.id == "ToyKit.RunToTarget")
    {
        return ", {speed=8, stopDistance=2}";
    }
    if (spec.id == "ToyKit.AdjustDistance")
    {
        return ", {speed=2, stopDistance=2}";
    }
    if (spec.id == "ToyKit.Strafe")
    {
        return ", {x=1}";
    }
    if (spec.id == "ToyKit.FollowLeader")
    {
        return ", {stopDistance=2}";
    }
    if (spec.walkOffset)
    {
        return ", {x=2, z=0, speed=2}";
    }
    if (spec.id == "ToyKit.PlayMotion")
    {
        return R"(, {name="idle", blendIn=0.1, loop=false})";
    }
    if (spec.id == "ToyKit.SetLight")
    {
        return R"(, {name="LightName", enabled=true})";
    }
    return {};
}

struct ActionLiteral
{
    size_t begin, end;
    int line;
    bool closed;

    std::string Complete(std::string_view text, const toy::kit::runtime::ActionSpec& spec) const
    {
        std::string result = spec.id;
        result += text[begin - 1];
        const auto pos = text.find_first_not_of(" \t", end + size_t(closed));
        const bool unfinished = pos == text.npos || text[pos] == '\n';
        if (unfinished || text[pos] == ')')
        {
            result += ActionArguments(spec);
        }
        if (unfinished)
        {
            result += ")";
        }
        return result;
    }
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
    std::vector<int> dynamicLines;
    bool annotated{};

    void Include(std::string_view id)
    {
        if (std::ranges::find(ids, id) == ids.end())
        {
            ids.emplace_back(id);
        }
    }
};

// Keep incomplete literals for completion. Only a complete first argument is a dependency.
inline ActionUsage ScanActions(std::string_view text, const toy::kit::gear::LuaSource& source)
{
    ActionUsage result;
    enum class Stage { Code, Context, Colon, Request, Argument, Delimiter };
    Stage stage = Stage::Code;
    int line = 0, call = 0;
    ActionLiteral literal{};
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
            if (span.kind == toy::kit::gear::LuaSource::Kind::Comment)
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
            const bool string = span.kind == toy::kit::gear::LuaSource::Kind::String;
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
                        result.literals.push_back(literal);
                        result.Include(text.substr(literal.begin, literal.end - literal.begin));
                    }
                    else
                    {
                        result.dynamicLines.push_back(call);
                    }
                }
                if (stage == Stage::Argument)
                {
                    if (string && !span.continuation && (c == '"' || c == '\'') && part.find('\\') == part.npos)
                    {
                        const bool closed = part.size() > 1 && part.back() == c;
                        literal = {span.begin + 1, span.end - size_t(closed), line, closed};
                        if (!closed)
                        {
                            result.literals.push_back(literal);
                        }
                        stage = closed ? Stage::Delimiter : Stage::Code;
                        break;
                    }
                    result.dynamicLines.push_back(call);
                }
                if (string)
                {
                    stage = Stage::Code;
                    break;
                }
                if (stage == Stage::Colon && part.substr(i).starts_with("request"))
                {
                    i += std::string_view("request").size() - 1;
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
    if (stage == Stage::Delimiter)
    {
        result.literals.push_back(literal);
    }
    return result;
}

inline ActionUsage ScanActions(std::string_view text)
{
    toy::kit::gear::LuaSource source;
    source.Highlight(text);
    return ScanActions(text, source);
}

inline std::vector<ActionLiteral> ActionLiterals(std::string_view text, const toy::kit::gear::LuaSource& source)
{
    return ScanActions(text, source).literals;
}
}

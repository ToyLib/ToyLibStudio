#pragma once
#include "LuaSource.h"
#include "Project.h"

namespace character_designer {
struct ActionLiteral
{
    size_t begin, end;
    int line;
    bool closed;

    std::string Complete(std::string_view text, const rt::ActionSpec& spec) const
    {
        std::string result = spec.id;
        result += text[begin - 1];
        const auto pos = text.find_first_not_of(" \t", end + size_t(closed));
        const bool unfinished = pos == text.npos || text[pos] == '\n';
        if (spec.requiresInput && (unfinished || text[pos] == ')')) result += ", input";
        if (spec.walkOffset && (unfinished || text[pos] == ')')) result += ", {x=2, z=0, speed=2}";
        if (unfinished) result += ")";
        return result;
    }
};

inline std::vector<ActionLiteral> ActionLiterals(std::string_view text, const LuaSource& source)
{
    std::vector<ActionLiteral> result;
    int line = 0;
    for (const auto& row : source.lines)
    {
        ++line;
        for (const auto& span : row.spans)
        {
            if (span.kind != LuaSource::Kind::String) continue;
            const auto quote = text[span.begin];
            if (quote != '"' && quote != '\'') continue;
            auto prefix = text.substr(row.offset, span.begin - row.offset);
            while (!prefix.empty() && (prefix.back() == ' ' || prefix.back() == '\t')) prefix.remove_suffix(1);
            if (!prefix.ends_with(":request(")) continue;
            bool closed = span.end > span.begin + 1 && text[span.end - 1] == quote;
            if (closed)
            {
                auto next = text.find_first_not_of(" \t", span.end);
                if (next != text.npos && text[next] == '.') continue; // computed ID
            }
            result.push_back({span.begin + 1, span.end - size_t(closed), line, closed});
        }
    }
    return result;
}
}

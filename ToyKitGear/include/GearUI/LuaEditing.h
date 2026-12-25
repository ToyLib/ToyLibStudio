#pragma once
#include "GearUI/LuaSource.h"
#include <imgui.h>

namespace toy::kit::gear::editing {
using View = std::string_view;
inline constexpr View pairs = "()[]{}\"\"''";

inline size_t Find(View text, View term, size_t pos, bool backwards)
{
    if (term.empty()) return View::npos;
    if (backwards)
    {
        auto found = pos ? text.rfind(term,pos-1) : View::npos;
        return found == View::npos ? text.rfind(term) : found;
    }
    auto found = text.find(term,pos);
    return found == View::npos ? text.find(term) : found;
}

inline std::string ReplaceAll(View text, View term, View replacement)
{
    std::string result;
    while (!term.empty())
    {
        auto p = text.find(term);
        if (p == View::npos) break;
        result += text.substr(0,p);
        result += replacement;
        text.remove_prefix(p+term.size());
    }
    return result.append(text);
}

inline const LuaSource::Span* LiteralAt(const LuaSource& source, size_t p)
{
    auto it = std::upper_bound(source.lines.begin(), source.lines.end(), p,
        [](size_t pos, const auto& line) { return pos < line.offset; });
    if (it == source.lines.begin()) return nullptr;
    for (const auto& span : (it-1)->spans)
    {
        if (span.begin > p) break;
        if (span.kind != LuaSource::Kind::Comment && span.kind != LuaSource::Kind::String) continue;
        if (p == span.begin && !span.continuation) continue;
        if (p < span.end || (p == span.end && !span.closed)) return &span;
    }
    return nullptr;
}

inline bool Code(const LuaSource& source, View, size_t p)
{
    return !LiteralAt(source,p);
}

inline std::pair<size_t,size_t> Match(const LuaSource& source, View text, size_t p)
{
    if (p && p <= text.size() && pairs.find(text[p-1]) != View::npos) --p;
    if (p < text.size() && pairs.find(text[p]) != View::npos)
    {
        if (text[p] == '\'' || text[p] == '"')
        {
            auto it = std::upper_bound(source.lines.begin(), source.lines.end(), p,
                [](size_t pos, const auto& line) { return pos < line.offset; });
            if (it == source.lines.begin()) return {View::npos,View::npos};
            for (auto s : (it-1)->spans)
                if (s.kind == LuaSource::Kind::String && s.closed && !s.continuation && s.begin+1 < s.end &&
                    (p == s.begin || p+1 == s.end) && text[s.begin] == text[s.end-1])
                    return {s.begin, s.end-1};
        }
        const auto k = pairs.find(text[p]);
        if (k < 6 && Code(source,text,p))
        {
            const int step = k%2 ? -1 : 1;
            int depth = 1;
            for (size_t j = p+step; j < text.size(); j += step)
            {
                if ((text[j] == pairs[k] || text[j] == pairs[k^1]) && Code(source,text,j))
                    depth += text[j] == pairs[k] ? 1 : -1;
                if (!depth) return {p,j};
            }
        }
    }
    return {View::npos,View::npos};
}

// All offsets are UTF-8 byte positions. LuaEditor records each edit as a single history entry.
inline void Replace(ImGuiInputTextCallbackData& d, int a, int b, const std::string& value, int start, int end)
{
    if (a != b) d.DeleteChars(a,b-a);
    if (!value.empty()) d.InsertChars(a,value.c_str());
    d.SelectionStart = start;
    d.CursorPos = d.SelectionEnd = end;
}

inline void Edit(ImGuiInputTextCallbackData& d, const LuaSource& source, char key)
{
    const View t(d.Buf,d.BufTextLen);
    int a = std::min(d.SelectionStart,d.SelectionEnd), b = std::max(d.SelectionStart,d.SelectionEnd);
    if (!d.HasSelection()) a = b = d.CursorPos;
    const int first = a ? int(t.rfind('\n',a-1)+1) : 0;
    if (key == '\n')
    {
        auto line = t.substr(first,a-first);
        std::string indent(line.substr(0,line.find_first_not_of(" \t")));
        line.remove_prefix(indent.size());
        const bool block = Code(source,t,a) && (line.ends_with(" then") || line.ends_with(" do") ||
            ((line.starts_with("function ") || line.starts_with("local function ") || line.find("= function(") != t.npos) && line.ends_with(")")));
        std::string value = "\n"+indent+(block ? "    " : "");
        int at = a+int(value.size());
        if (block && t.find_first_not_of(" \r\n\t",b) == t.npos && !line.starts_with("elseif "))
            value += "\n"+indent+"end";
        Replace(d,a,b,value,at,at);
    }
    else if (key == '\t' && a == b)
        Replace(d,a,b,"    ",a+4,a+4);
    else if (key == '/' || key == '\b' || key == '\t')
    {
        const int last = int(std::min(t.size(),t.find('\n', b > a ? b-1 : b)));
        auto lines = t.substr(first,last-first);
        bool remove = true;
        for (auto line = lines;;)
        {
            if (!line.starts_with("--")) remove = false;
            auto n = line.find('\n');
            if (n == t.npos) break;
            line.remove_prefix(n+1);
        }
        std::string out;
        for (;;)
        {
            auto line = lines.substr(0,lines.find('\n'));
            std::string prefix;
            size_t cut = 0;
            if (key == '\t') prefix = "    ";
            else if (key == '\b') cut = line.starts_with("\t") ? 1 : std::min<size_t>(4,line.find_first_not_of(' '));
            else if (remove) cut = line.starts_with("-- ") ? 3 : 2;
            else prefix = "-- ";
            out += prefix;
            out += line.substr(std::min(line.size(),cut));
            if (line.size() == lines.size()) break;
            out += '\n';
            lines.remove_prefix(line.size()+1);
        }
        int end = first + int(out.size()) + (b > last);
        Replace(d,first,last,out,a == b ? std::max(first,a+end-last) : first,end);
        if (a == b) d.SelectionEnd = d.CursorPos = d.SelectionStart;
    }
    else
    {
        auto k = pairs.find(key);
        const auto* literal = LiteralAt(source,a);
        const bool closingQuote = k >= 6 && literal && literal->kind == LuaSource::Kind::String &&
                                  literal->closed && literal->end == size_t(a+1);
        if (a == b && size_t(a) < t.size() && t[a] == key && ((!literal && k%2) || closingQuote))
            d.CursorPos = d.SelectionStart = d.SelectionEnd = a+1;
        else if (k%2 || literal)
            Replace(d,a,b,std::string(1,key),a+1,a+1);
        else
            Replace(d,a,b,key+std::string(t.substr(a,b-a))+pairs[k+1],a+1,b+1);
    }
}
}

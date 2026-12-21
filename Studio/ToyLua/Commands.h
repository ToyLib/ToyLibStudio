#pragma once
#include <string_view>
namespace toylua
{
struct Command
{
    std::string_view signature;
    const char* help;
    std::string_view name() const { return signature.substr(0, signature.find('(')); }
};
inline constexpr Command commands[] = {
    {"cls(c)", "画面を消去（初期値は黒）"},
    {"color(c)", "描画色。color(r,g,b) も可"},
    {"pset(x,y,c)", "点を描く"},
    {"preset(x,y)", "点を黒に戻す"},
    {"point(x,y)", "色番号または RGB を取得"},
    {"line(x1,y1,x2,y2,c)", "線"},
    {"box(x1,y1,x2,y2,c)", "長方形"},
    {"boxfill(x1,y1,x2,y2,c)", "塗りつぶし"},
    {"circle(x,y,r,c)", "円"},
    {"paint(x,y,c)", "同じ色の領域を塗る"},
    {"print(...)", "コンソールに表示"}
};
}

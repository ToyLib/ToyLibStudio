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
    {"wait()", "画面を更新し次のフレームまで待つ"},
    {"flip()", "描画を反映して次のフレームへ"},
    {"sleep(ms)", "指定ミリ秒待つ"},
    {"time()", "実行開始からの秒数"},
    {"key(name)", "押しているキー（left, space, a など）"},
    {"inkey()", "押されたキーを順に取得。入力なしは空文字"},
    {"mouseX()", "マウスの X 座標"},
    {"mouseY()", "マウスの Y 座標"},
    {"mouseButton(n)", "左 1、右 2、中 3"},
    {"print(...)", "コンソールに表示"}
};
}

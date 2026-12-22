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
    {"circlefill(x,y,r,c)", "塗りつぶし円"},
    {"ellipse(x,y,rx,ry,c)", "楕円"},
    {"arc(x,y,r,a,b,c)", "右が0度。時計回りに a 度から b 度まで"},
    {"triangle(x1,y1,x2,y2,x3,y3,c)", "三角形"},
    {"polygon({x1,y1,x2,y2,...},c)", "多角形の輪郭"},
    {"camera(x,y,z)", "視点を設定。初期値は (0,3,8)"},
    {"lookat(x,y,z)", "注視点を設定。初期値は原点"},
    {"rotateY(deg)", "原点の Y 軸まわりの角度を設定。cls で 0 に戻る"},
    {"cube(x,y,z,size,c)", "中心と一辺の長さで立方体を描く"},
    {"sphere(x,y,z,r,c)", "中心と半径で球を描く"},
    {"floor3d(size,c,grid)", "床と接地影。grid は格子間隔（省略で無地）。立体より先に描く"},
    {"line3d(x1,y1,z1,x2,y2,z2,c)", "空間の2点を結ぶ"},
    {"text(x,y,str,c)", "左上から文字を表示"},
    {"get(x1,y1,x2,y2)", "矩形を切り取って返す（元の絵は保持）"},
    {"put(x,y,image)", "画像を転写"},
    {"palette(i,r,g,b)", "パレットの色を変更"},
    {"scroll(dx,dy,c)", "画面を移動し、空いた部分を c で塗る"},
    {"screen(w,h)", "解像度を変更して消去。最大1280×960"},
    {"savepng(name)", "Workspace に保存。例 savepng(\"art.png\")"},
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

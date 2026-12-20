# Lua 5.5.1

[公式配布アーカイブ](https://www.lua.org/ftp/lua-5.5.1.tar.gz) の `src/` から
ライブラリ用の C ソースとヘッダーを変更せずに収録しています。
SHA-256 は `1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce` です。
[MIT ライセンス](LICENSE) は lua.h から抜粋しています。

更新時は Makefile と、独自の main を持つ lua.c、luac.c を除外してください。
CMake と Xcode はこのディレクトリの C ソースを自動でビルドします。
ToyKit の C++ 実装からは `#include <lua.hpp>` で利用できます。

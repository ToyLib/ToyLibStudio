#pragma once

#include "KitCore/Project/DefinitionPaths.h"
#include <string>

namespace toy::kit {

// ゲームの登録内容から開発用の API 一覧を作る。実行中の個体や Studio は不要。
class CharacterAPIExporter
{
public:
    // 両関数ともモジュールのない作品では false を返す。未知の作品や I/O エラーは例外。
    static bool Export(const std::string& game, const DefinitionPaths& paths);

    // ファイルを変更せずに照合し、欠落や差分があれば対象パス付きで例外を送出する。
    static bool Verify(const std::string& game, const DefinitionPaths& paths);
};

} // namespace toy::kit

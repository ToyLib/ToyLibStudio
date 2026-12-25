#include "PrologueScene.h"
#include "TitleScene.h"

namespace onitaiji {

void PrologueScene::DefineUI()
{
    const auto returnToTitle = [this] { RequestChange(TitleScene::SceneID); };
    if (!SetupStagedDialogue(returnToTitle)) returnToTitle();
}

} // namespace onitaiji

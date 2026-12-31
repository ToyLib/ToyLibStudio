#include "../Field/PeachCommands.h"
#include "VillageScene.h"
#include "Utils/Log.h"
#include "KitGameplay/MovementUtil.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{

void VillageScene::BindObjectiveText()
{
    BindBossGauge("VillageWaveBoss", "影の大鬼");
    // 祖父母の両方に話を聞く各段階の目標を確認する。
    const auto& phases = Phases().Desc().phases;
    for (const auto* phase : {"Home", "OldPromise", "AskElders"})
    {
        const auto state = phases.find(phase);
        for (const auto* id : {"Grandfather", "Grandmother"})
        {
            if (state == phases.end() || std::ranges::none_of(state->second.transitions,
                [id](const auto& transition) { return transition.objective == id; }))
            {
                toy::LogError("Village: missing objective %s/%s", phase, id);
                RequestChange("Title");
                return;
            }
        }
    }

    Hud().BindText("PeachKeys", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        if ((phase != "PeachPowers" && phase != "SealPurified") || mLost)
        {
            return {};
        }
        const auto enabled = AvailablePeaches();
        std::string keys{"L2＋ "};
        for (std::size_t i = 0; i < kPeachCommands.size(); ++i)
        {
            if (!enabled[i])
            {
                continue;
            }
            keys += std::string(kPeachCommands[i].key) + " " + kPeachCommands[i].label;
            if (mCooldowns[i] > 0.f)
            {
                keys += " " + std::to_string(static_cast<int>(std::ceil(mCooldowns[i]))) + "秒";
            }
            keys += "　　";
        }
        return keys;
    });
    Hud().BindText("Objective", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        const auto& goals = Phases().Objectives();
        if (phase == "VillageReturnSupper")
        {
            return mSupperLine;
        }
        if (phase.starts_with("VillageReturnFinal"))
        {
            return FinaleLine();
        }
        if (phase == "VillageReturnNewborn")
        {
            if (mReturnCut.Elapsed() < mDirection.cuts.at("Newborn").cues.at("Caption1"))
            {
                return "お爺さん「なあ、婆さん。あの日も、こんな朝じゃったな」";
            }
            if (mReturnCut.Elapsed() < mDirection.cuts.at("Newborn").cues.at("Caption2"))
            {
                return "お婆さん「『明日の朝は、必ず川へ行ってくれ』って。あたしゃ一睡もできなくてねえ」";
            }
            if (mReturnCut.Elapsed() < mDirection.cuts.at("Newborn").cues.at("Caption3"))
            {
                return "お爺さん「川で拾った桃が割れて、小さな手がわしの指を握ったんじゃ」";
            }
            if (mReturnCut.Elapsed() < mDirection.cuts.at("Newborn").cues.at("Caption4"))
            {
                return "お婆さん「その手の小さかったこと。……おまえだよ、桃太郎」";
            }
            return {};
        }
        if (phase == "VillageReturnPeach")
        {
            if (mReturnCut.Elapsed() < mDirection.cuts.at("Peach").cues.at("Caption1") || mReturnCut.Elapsed() >= mDirection.cuts.at("Peach").Duration())
            {
                return {};
            }
            if (mReturnCut.Elapsed() < mDirection.cuts.at("Peach").cues.at("Caption2"))
            {
                return "桃太郎「爺さま、婆さま！　ただいま！」";
            }
            if (mReturnCut.Elapsed() < mDirection.cuts.at("Peach").cues.at("Caption3"))
            {
                return "桃太郎「見て。川上から、この桃が流れてきたんだ」";
            }
            return "桃太郎「ほら……中から、赤ん坊の声がするんだよ」";
        }
        if (phase == "VillageReturnMorningWalk")
        {
            return "朝の村　祠の奥の道から清流へ向かおう";
        }
        if (phase.starts_with("VillageReturn"))
        {
            return {};
        }
        if (phase == "VillageDawn")
        {
            return "第三幕　鬼と桃　　夜明けの村　家の前の婆さまに話しかけよう";
        }
        if (phase == "VillageCoastRoad")
        {
            return NearCoastRoad() ? "［" + ButtonLabel(toy::Button::A) + "］三獣と海岸へ出発する" :
                "きびだんごを六つ受け取った　祠を背に、村の入口へ向かおう";
        }
        if (phase == "VillageDeparture")
        {
            return {};
        }
        if (phase == "BlackTablet")
        {
            if (mTablet.mView)
            {
                return "黒い木札の割れ目に、金色の紋が……。";
            }
            if (NearTablet())
            {
                return "［" + ButtonLabel(toy::Button::A) + "］黒い木札を拾う";
            }
            return "犬丸「桃太郎！　影が消えたあとに、何か落ちてるよ！」";
        }
        if (phase == "TabletMemory")
        {
            return {};
        }
        if (phase == "EldersSilent")
        {
            return "割れた黒い木札には、師匠の杖と同じ紋が刻まれていた。";
        }
        if (phase == "PillarRises")
        {
            return mTremor.mCut.Elapsed() < mDirection.cuts.at("Tremor").cues.at("Caption1") ? "ゴゴゴゴ……！" : "山の向こうから、黒い光が立ち昇る。";
        }
        if (phase == "IslandSeal")
        {
            return {};
        }
        if (phase == "SealRevealed")
        {
            return "羅刹丸の守っていた封印について、家の前のお爺さんに聞こう";
        }
        if (phase == "SilentVillage")
        {
            return SearchObjective();
        }
        if (phase == "GrandmotherFound")
        {
            if (mSearch.mRecovery.Playing())
            {
                return "草原の桃の光が、お婆さんを包んでいく……";
            }
            return NearGrandmother() ? "L2＋←　草原の桃でお婆さんを回復しよう" : "祠のお婆さんのそばへ戻ろう";
        }
        if (phase == "GrandmotherHealed")
        {
            return mTablet.mView ? "黒い木札のひびから、青い光がこぼれる……" :
                "師匠とお爺さんは鬼ヶ島へ　L2＋↑　雪原の桃で黒い木札の記憶を映そう";
        }
        if (phase == "TabletEcho" || phase == "SealMemory" || phase == "SealMemoryFade")
        {
            return {};
        }
        if (phase == "AfterSealMemory")
        {
            return "桃に宿した「あの子」の命……。";
        }
        if (phase == "VillageWave1")
        {
            const auto& pack = goals.at("ApproachPack");
            const auto count = std::to_string(pack.current) + " / " + std::to_string(pack.required);
            return "村防衛戦　第一波　" + count + "　" +
                (mHintTime > 0.f ? mPeachHint : "犬丸と影の獣を倒そう");
        }
        if (phase == "FirstWaveCleared")
        {
            return "第一波を撃退した！　空から羽ばたく音が……";
        }
        if (phase.starts_with("VillageWave2"))
        {
            const bool east = phase.starts_with("VillageWave2East");
            const auto* group = east ? "EastShadows" : "WestShadows";
            const auto it = goals.find(group);
            const int count = (east ? 2 : 0) + (it == goals.end() ? 0 : it->second.current);
            const auto title = "村防衛戦　第二波　" + std::to_string(count) + " / 4　";
            if (mHintTime > 0.f)
            {
                return title + mPeachHint;
            }
            if (phase.ends_with("Mist"))
            {
                if (mPlayer && toy::kit::NearXZ(mPlayer->GetPosition(), PackCenter(), kPackRadius))
                {
                    return title + "L2＋↑　雪原の桃で影を映そう";
                }
                return title + (east ? "参道の奥の霧" : "祠寄りの霧") + "に近づこう";
            }
            return title + "犬丸と翡翠と一緒に影の獣を倒そう";
        }
        if (phase == "SecondWaveCleared")
        {
            return "第二波を撃退した！　参道を誰かが駆けてくる……";
        }
        if (phase == "VillageWave3")
        {
            const auto* seal = PlacedActor("ShadowSeal").Resolve();
            const bool near = seal && mPlayer && toy::kit::NearXZ(mPlayer->GetPosition(), seal->GetPosition(), 4.f);
            return near ? "村防衛戦　第三波　L2＋→　山岳の桃で発生源を浄化しよう" :
                          "村防衛戦　第三波　獣が復活する！　参道の黒い印に近づこう";
        }
        if (phase == "VillageWave3Purified")
        {
            return "村防衛戦　第三波　発生源を浄化した！　残り " + std::to_string(mThirdWave.mRiftBeasts.Remaining()) + " 体";
        }
        if (phase == "ThirdWaveCleared")
        {
            return "第三波を撃退した！　獣の影が集まっていく……";
        }
        if (phase == "VillageWaveBoss")
        {
            return "村防衛戦　犬丸、翡翠、猿吉と影の大鬼を倒そう　L2＋← で回復";
        }
        if (phase == "ShadowOniDefeated")
        {
            return "影の大鬼を倒した！　黒い木札のひびから光が……";
        }
        if (phase == "VisionFades")
        {
            return "桃太郎「待って、師匠……！」";
        }
        if (phase == "ActEnd")
        {
            return "";
        }
        if (phase == "RevisitLands")
        {
            return "草原・雪原・山岳をもう一度巡ろう　［" + ButtonLabel(toy::Button::Start) + "］行き先を選ぶ";
        }
        if (phase == "Dusk")
        {
            return "……ひぐらしの声が、やんだ。";
        }
        if (phase == "BeyondShrine")
        {
            return "犬丸を追って、祠の奥から清流へ向かおう";
        }
        if (phase == "HomeAgain")
        {
            return "故郷の村　帰郷の章を終えた　自由に散策しよう";
        }
        if (phase == "OldFriends")
        {
            if (mNight.mCut.Elapsed() >= mDirection.cuts.at("NightShrine").cues.at("Caption1") +
                mDirection.cuts.at("NightShrine").shots.front().duration)
            {
                return "……祠の紋が、桃の光に応えている。";
            }
            if (mNight.mCut.Elapsed() >= mDirection.cuts.at("NightShrine").cues.at("Caption1"))
            {
                return "桃太郎「袋の中が、あったかい……！」";
            }
            return "桃太郎「親友だったのに……どうして師匠はぼくに鬼退治を？」";
        }
        if (phase == "Unseal")
        {
            return mUnseal.mCut.Elapsed() < mDirection.cuts.at("Unseal").shots.at(0).duration ? "三つの桃の光が、ひとつの紋に重なる……。"
                                            : "封印が解け、石段の奥から古い石碑がせり上がる。";
        }
        if (phase == "AfterOath")
        {
            return "桃太郎「刀を取らずにすむ道……じゃあ、どうしてぼくに剣を？」";
        }
        if (phase == "PeachPowers" || phase == "SealPurified")
        {
            if (mHintTime > 0.f)
            {
                return mPeachHint;
            }
            if (phase == "SealPurified")
            {
                return mDefense.mBeast.Resolve() && !mDefense.mBeast.Resolve()->IsDefeated()
                    ? "お婆さん「もう影は蘇らんよ。今じゃ、桃太郎！」" : "犬丸「もう、あの影の匂いはしないよ！」";
            }
            if (mRevealTime > 0.f)
            {
                return "祠の前の印に近づき、L2＋→で浄化しよう　残り" +
                    std::to_string(static_cast<int>(std::ceil(mRevealTime))) + "秒";
            }
            return "三つの桃の力　L2＋↑で祠の前に隠れた印を探そう";
        }
        if (phase == "ShadowBattle" || phase == "PeachLesson")
        {
            if (mDefense.mBeastCount > 0 && (!mDefense.mBeast.Resolve() || mDefense.mBeast.Resolve()->IsDefeated()))
            {
                return "……倒したはずの影が、また霧の中に集まっていく。";
            }
            return mDefense.mBeastCount > 1 ? "犬丸「また出てきた！　桃太郎、あの霧からだ！」"
                                   : "犬丸と影の獣を倒そう　L2＋B 剣攻撃　L2＋Y 火球";
        }
        if (phase == "PromiseKept")
        {
            if (mMist.mCut.Elapsed() >= mDirection.cuts.at("Mist").cues.at("Caption1"))
            {
                return "祠から黒い霧があふれ、石灯籠の火が消えていく……。";
            }
            return "桃太郎「羅刹丸は……ずっとぼくを守ってくれてたんだ」";
        }
        if (phase == "Stele")
        {
            return "桃太郎「この角……羅刹丸だ。隣の三人は……？」";
        }
        if (phase == "NightShrine")
        {
            const auto* shrine = PlacedActor("PeachShrine").Resolve();
            if (shrine && mPlayer && toy::kit::NearXZ(mPlayer->GetPosition(), shrine->GetPosition(), 4.5f))
            {
                return "三つの桃が、祠の前で静かに脈打っている。";
            }
            return "三つの桃を持って、光の柱が立つ祠へ向かおう";
        }
        if (phase == "Home" || phase == "OldPromise" || phase == "AskElders")
        {
            if (auto it = goals.find("Grandfather"); it != goals.end() && it->second.Complete())
            {
                return "井戸のそばのお婆さんに話しかけよう";
            }
            if (auto it = goals.find("Grandmother"); it != goals.end() && it->second.Complete())
            {
                return "茅葺きの家の前のお爺さんに話しかけよう";
            }
            if (phase == "AskElders")
            {
                return "師匠と羅刹丸のことを、お爺さんとお婆さんに聞こう";
            }
            return phase == "Home" ? "故郷の村　お爺さんとお婆さんにただいまを言おう"
                                   : "師匠と同じ桃の紋だ……　二人に話を聞いてみよう";
        }
        if (phase == "FindShrine")
        {
            return "石灯籠をたどり、村の奥の祠を調べよう";
        }
        return {};
    });
}

} // namespace onitaiji

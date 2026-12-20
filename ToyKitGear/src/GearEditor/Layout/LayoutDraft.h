#pragma once

#include "KitScene/SceneLayoutDocument.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <map>

namespace toy::kit::gear {

//=============================================================================
// LayoutDraft
//  シーンの配置を直接書き換えず、編集用の行に元の JSON と配置への参照を保持する。
//  行を移動しても source は元の配置を指す。複製・保存時にはゲーム固有の属性も引き継ぐ。
//=============================================================================
class LayoutDraft
{
public:
    using Json = nlohmann::json;
    enum Kind { Player, NPC, Companion, Static, Particle, Enemy, Marker };
    struct Row
    {
        Json data;
        Json initial;
        const Vector3* source;

        Vector3 Position() const
        {
            const auto& p = data.at("position");
            return Vector3(p[0].get<float>(), p[1].get<float>(), p[2].get<float>());
        }

        // いずれかの成分が非有限なら、部分的な書き換えを避けて現在の座標を維持する。
        void Move(Vector3 p)
        {
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
            {
                return;
            }
            auto number = [](float value) {
                double rounded = std::round(double(value) * 1000) / 1000;
                return static_cast<float>(rounded) == value ? rounded : double(value);
            };
            data["position"] = {number(p.x), number(p.y), number(p.z)};
        }
    };
    struct Group
    {
        Kind kind;
        std::string name;
        std::vector<Row> rows;
        Json spawner;
    };
    // 候補一覧と Top View は未保存の移動・追加・削除を同じ順序で反映する。
    enum class PatrolFilter { All, Assigned };
    std::map<std::string, std::vector<Vector3>> PatrolGroups(PatrolFilter filter = PatrolFilter::All) const
    {
        std::map<std::string, std::vector<Vector3>> result;
        if (filter == PatrolFilter::Assigned)
        {
            for (const auto& g : groups)
            {
                if (g.kind == NPC)
                {
                    for (const auto& row : g.rows)
                    {
                        if (row.data.contains("patrolGroup"))
                        {
                            result.try_emplace(row.data.at("patrolGroup").get<std::string>());
                        }
                    }
                }
            }
            if (result.empty())
            {
                return result;
            }
        }
        for (const auto& g : groups)
        {
            if (g.kind != Marker)
            {
                continue;
            }
            for (const auto& row : g.rows)
            {
                const auto name = row.data.value("group", std::string{});
                if (name.empty() || (filter == PatrolFilter::Assigned && !result.contains(name)))
                {
                    continue;
                }
                result[name].push_back(row.Position());
            }
        }
        std::erase_if(result, [](const auto& pair) { return pair.second.size() < MarkerView::MinPatrolPoints; });
        return result;
    }

    NameBoardDistance nameBoard;
    Background2DDesc background2D;
    ScenePostEffectSettings postEffect{};
    std::optional<PlayArea> playArea;
    // 元の地形の順番を保持し、削除で行が詰まっても別の海を変更しない。
    std::vector<const GroundDesc*> groundSources;
    std::vector<Json> grounds;
    size_t groundIndex{};

    void AddGround(Json entry)
    {
        groundIndex = grounds.size();
        grounds.push_back(std::move(entry));
        groundSources.resize(grounds.size(), nullptr);
    }

    void RemoveGround()
    {
        if (groundIndex >= grounds.size())
        {
            return;
        }
        grounds.erase(grounds.begin()+groundIndex);
        if (groundIndex < groundSources.size())
        {
            groundSources.erase(groundSources.begin()+groundIndex);
        }
        if (groundIndex && groundIndex == grounds.size())
        {
            --groundIndex;
        }
    }

    std::vector<Group> groups;
    size_t group  { 0 };
    size_t index  { 0 };
    bool selected           { false };

    explicit LayoutDraft(const SceneLayoutDocument& document)
        : nameBoard(document.desc.nameBoard), background2D(document.desc.background2D), postEffect(document.desc.postEffect),
          playArea(document.desc.playArea), root(Json::parse(document.sourceJson))
    {
        if (root.contains("ground"))
        {
            for (const auto& ground : document.desc.grounds)
            {
                groundSources.push_back(&ground);
            }
            root.at("ground").get_to(grounds);
        }
        groups.push_back({Player, "Player", {}, {}});
        if (document.desc.player)
        {
            groups.back().rows.push_back({root.at("player"), root.at("player"), &document.desc.player->position});
        }

        auto placements = [&](Kind kind, const char* key, const char* name, const auto& items) {
            groups.push_back({kind, name, {}, {}});
            if (!root.contains(key))
            {
                return;
            }
            auto& rows = groups.back().rows;
            for (const auto& entry : root.at(key))
            {
                rows.push_back({entry, entry, &items.at(rows.size()).position});
            }
        };
        placements(NPC, "npcs", "NPCs", document.desc.npcs);
        placements(Particle, "particles", "Particles", document.desc.particles);
        placements(Companion, "companions", "Companions", document.desc.companions);
        placements(Static, "staticObjects", "Static objects", document.desc.staticObjects);
        groups.push_back({Marker, "Markers", {}, {}});
        for (size_t i = 0; i < document.desc.markers.size(); ++i)
        {
            const auto& item = root.at("markers").at(i);
            groups.back().rows.push_back({item, item, &document.desc.markers[i].position});
        }
        for (size_t i = 0; i < document.desc.spawners.size(); ++i)
        {
            const auto& src = document.desc.spawners[i];
            const auto& obj = root.at("spawners").at(i);
            groups.push_back({Enemy, src.type, {}, obj});
            for (size_t j = 0; j < src.points.size(); ++j)
            {
                const auto& point = obj.at("points").at(j);
                groups.back().rows.push_back({point, point, &src.points[j].position});
            }
        }
    }

    Row& Current() { return groups.at(group).rows.at(index); }

    void Add(Kind kind, const std::string& type)
    {
        const Vector3 pos = selected ? Current().Position() : Vector3::Zero;
        size_t dest = 0;
        for (; dest < groups.size(); ++dest)
        {
            if (groups[dest].kind == kind && (kind != Enemy || groups[dest].name == type))
            {
                break;
            }
        }
        if (dest == groups.size())
        {
            groups.push_back({Enemy, type, {}, {{"type", type}, {"respawnDelaySec", 10.0}}});
        }
        Json data = Json::object();
        if (kind != Enemy && kind != Marker)
        {
            data["type"] = type;
            if (kind == Static && type.starts_with("Capture/"))
            {
                data["worldSurface"] = true;
            }
        }
        else if (kind == Enemy)
        {
            data["onTop"] = false;
        }
        Append(dest, data, pos);
    }

    void Duplicate()
    {
        auto pos = Current().Position();
        pos.x += 1.0f;
        auto copy = Current().data;
        copy.erase("captureId");
        copy.erase("targetId");
        Append(group, copy, pos);
    }

    void Delete()
    {
        auto& rows = groups.at(group).rows;
        rows.erase(rows.begin() + index);
        selected = false;
    }

    Json Serialize() const
    {
        auto out = root;
        out["nameBoard"] = {{"maxDistance", nameBoard.maxDistance}, {"fadeDistance", nameBoard.fadeDistance}};
        out["postEffect"] = {{"stage0", WriteStage(postEffect[0])}, {"stage1", WriteStage(postEffect[1])}};
        out["background2D"] = {{"enabled", background2D.enabled}, {"texture", background2D.texture},
                               {"fit", BackgroundFitNames[static_cast<int>(background2D.fit)]}};
        if (playArea)
        {
            auto& area = out["playArea"];
            area["min"] = {playArea->min.x, playArea->min.z};
            area["max"] = {playArea->max.x, playArea->max.z};
        }
        else
        {
            out.erase("playArea");
        }
        if (grounds.empty())
        {
            out.erase("ground");
        }
        else
        {
            out["ground"] = grounds;
        }
        Json spawners = Json::array();
        for (const auto& g : groups)
        {
            if (g.kind == Player)
            {
                if (!g.rows.empty())
                {
                    out["player"] = g.rows.front().data;
                }
                continue;
            }
            Json items = Json::array();
            for (const auto& r : g.rows)
            {
                items.push_back(r.data);
            }
            if (g.kind == Enemy)
            {
                auto spawner = g.spawner;
                spawner["points"] = std::move(items);
                spawners.push_back(std::move(spawner));
            }
            else
            {
                const char* key = g.kind == NPC ? "npcs" : g.kind == Companion ? "companions" :
                                  g.kind == Particle ? "particles" : g.kind == Marker ? "markers" : "staticObjects";
                if (!items.empty() || out.contains(key))
                {
                    out[key] = std::move(items);
                }
            }
        }
        if (!spawners.empty() || out.contains("spawners"))
        {
            out["spawners"] = std::move(spawners);
        }
        return out;
    }

private:
    static Json WriteStage(const SceneEffectStage& s)
    {
        Json value = {{"type", PostEffectNames[static_cast<int>(s.effect.type)]}};
        if (s.animate)
        {
            value["animation"] = {{"start", s.start}, {"end", s.end}, {"duration", s.duration},
                                  {"loop", s.loop}, {"pingPong", s.pingPong}};
        }
        else
        {
            value["intensity"] = s.effect.intensity;
        }
        return value;
    }

    Json root;
    void Append(size_t dest, Json data, Vector3 pos)
    {
        group = dest;
        auto& rows = groups[group].rows;
        if (groups[group].kind == Marker)
        {
            size_t n = 1;
            std::string id;
            do
            {
                id = "Marker" + std::to_string(n++);
            } while (std::ranges::any_of(rows, [&](const Row& row) { return row.data.at("id") == id; }));
            data["id"] = id;
        }
        index = rows.size();
        rows.push_back({std::move(data), {}, nullptr});
        Current().Move(pos);
        Current().initial = Current().data;
        selected = true;
    }
};

} // namespace toy::kit::gear

#pragma once

#include "GearUI/Text.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <variant>
#include <algorithm>
#include <map>

namespace toy::kit::gear {

// 編集値は desc に集約する。行は配列の再確保をまたいで添字で編集先を引く。
class LayoutDraft
{
public:
    enum Kind { Player, NPC, Companion, Static, Particle, Enemy, Marker };
    using Value = std::variant<PlacementDesc, MarkerDesc, SpawnPointDesc>;

    struct Row
    {
        Value initial;
        const Vector3* source;
        int editId;
        SceneLayoutDesc* desc;
        Kind kind;
        size_t index, spawnerIndex;

        PlacementDesc* Placement() const
        {
            switch (kind)
            {
            case Player: return &desc->player.value();
            case NPC: return &desc->npcs.at(index);
            case Companion: return &desc->companions.at(index);
            case Particle: return &desc->particles.at(index);
            case Static: return &desc->staticObjects.at(index);
            default: return nullptr;
            }
        }

        MarkerDesc& MarkerData() const { return desc->markers.at(index); }
        SpawnPointDesc& Point() const { return desc->spawners.at(spawnerIndex).points.at(index); }

        const std::string& Label(const std::string& fallback) const
        {
            if (kind == Marker)
            {
                return MarkerData().id;
            }
            const auto* p = Placement();
            return p && !p->type.empty() ? p->type : fallback;
        }

        Value Snapshot() const
        {
            if (kind == Marker)
            {
                return MarkerData();
            }
            if (kind == Enemy)
            {
                return Point();
            }
            return *Placement();
        }

        void Revert()
        {
            if (kind == Marker)
            {
                MarkerData() = std::get<MarkerDesc>(initial);
            }
            else if (kind == Enemy)
            {
                Point() = std::get<SpawnPointDesc>(initial);
            }
            else
            {
                *Placement() = std::get<PlacementDesc>(initial);
            }
        }

        bool Changed() const
        {
            if (kind == Marker)
            {
                return MarkerData() != std::get<MarkerDesc>(initial);
            }
            if (kind == Enemy)
            {
                return Point() != std::get<SpawnPointDesc>(initial);
            }
            return *Placement() != std::get<PlacementDesc>(initial);
        }

        bool OnTop() const { return kind == Enemy ? Point().onTop : kind != Marker && Placement()->onTop; }
        Vector3 Position() const
        {
            if (kind == Marker)
            {
                return MarkerData().position;
            }
            return kind == Enemy ? Point().position : Placement()->position;
        }

        void Move(Vector3 p)
        {
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
            {
                return;
            }
            if (kind == Marker)
            {
                MarkerData().position = p;
            }
            else if (kind == Enemy)
            {
                Point().position = p;
            }
            else
            {
                Placement()->position = p;
            }
        }
    };
    struct Group
    {
        Kind kind;
        std::string name;
        std::vector<Row> rows;
        size_t spawnerIndex{};
    };

    enum class PatrolFilter { All, Assigned };
    std::map<std::string, std::vector<Vector3>> PatrolGroups(PatrolFilter filter = PatrolFilter::All) const
    {
        std::map<std::string, std::vector<Vector3>> result;
        if (filter == PatrolFilter::Assigned)
        {
            for (const auto& npc : desc.npcs)
            {
                if (!npc.patrolGroup.empty())
                {
                    result.try_emplace(npc.patrolGroup);
                }
            }
        }
        for (const auto& marker : desc.markers)
        {
            if (!marker.group.empty() && (filter == PatrolFilter::All || result.contains(marker.group)))
            {
                result[marker.group].push_back(marker.position);
            }
        }
        std::erase_if(result, [](const auto& pair) { return pair.second.size() < MarkerView::MinPatrolPoints; });
        return result;
    }

    SceneLayoutDesc desc;
    // 元の地形の順番を保持し、削除で行が詰まっても別の海を変更しない。
    std::vector<const GroundDesc*> groundSources;
    size_t groundIndex{};

    void AddGround(GroundDesc entry)
    {
        groundIndex = desc.grounds.size();
        desc.grounds.push_back(std::move(entry));
        groundSources.resize(desc.grounds.size(), nullptr);
    }

    void RemoveGround()
    {
        if (groundIndex >= desc.grounds.size())
        {
            return;
        }
        desc.grounds.erase(desc.grounds.begin()+groundIndex);
        if (groundIndex < groundSources.size())
        {
            groundSources.erase(groundSources.begin()+groundIndex);
        }
        if (groundIndex && groundIndex == desc.grounds.size())
        {
            --groundIndex;
        }
    }

    std::vector<Group> groups;
    size_t group{};
    size_t index{};
    bool selected{};

    LayoutDraft(const LayoutDraft&) = delete;
    LayoutDraft& operator=(const LayoutDraft&) = delete;
    // プレビューの参照先は下書きより長く生存する必要がある。
    LayoutDraft(SceneLayoutDocument&&, const SceneLayoutDesc* = nullptr) = delete;
    explicit LayoutDraft(const SceneLayoutDocument& document, const SceneLayoutDesc* runtime = nullptr)
        : source(runtime ? runtime : &document.desc)
    {
        RevertAll(document);
    }

    void RevertAll(const SceneLayoutDocument& document)
    {
        groups.clear();
        groundSources.clear();
        group = index = groundIndex = 0;
        selected = false;
        desc = document.desc;
        const auto& src = document.desc;
        const auto& live = *source;
        for (const auto& ground : live.grounds)
        {
            groundSources.push_back(&ground);
        }
        groups.push_back({Player, "Player", {}});
        if (src.player)
        {
            Track(*src.player, &live.player->position, groups.back());
        }
        auto add = [&](Kind kind, const std::string& name, const auto& items, const auto& targets, size_t spawner = 0) {
            groups.push_back({kind, name, {}, spawner});
            for (size_t i = 0; i < items.size(); ++i)
            {
                Track(items[i], &targets.at(i).position, groups.back());
            }
        };
        add(NPC, "NPCs", src.npcs, live.npcs);
        add(Particle, "Particles", src.particles, live.particles);
        add(Companion, "Companions", src.companions, live.companions);
        add(Static, "Static objects", src.staticObjects, live.staticObjects);
        add(Marker, "Markers", src.markers, live.markers);
        for (size_t i = 0; i < src.spawners.size(); ++i)
        {
            add(Enemy, src.spawners[i].type, src.spawners[i].points, live.spawners.at(i).points, i);
        }
    }

    const SceneLayoutDesc& Source() const { return *source; }
    Row& Current() { return groups.at(group).rows.at(index); }

    void Add(Kind kind, const std::string& type)
    {
        if (kind == Player && desc.player)
        {
            return;
        }
        const Vector3 pos = selected ? Current().Position() : Vector3::Zero;
        auto it = std::ranges::find_if(groups, [&](const Group& g) {
            return g.kind == kind && (kind != Enemy || g.name == type);
        });
        group = it - groups.begin();
        if (it == groups.end())
        {
            groups.push_back({Enemy, type, {}, desc.spawners.size()});
            desc.spawners.push_back({.type=type});
        }
        if (kind == Enemy)
        {
            Append(SpawnPointDesc{.position=pos});
        }
        else if (kind == Marker)
        {
            Append(MarkerDesc{.position=pos});
        }
        else
        {
            Append(PlacementDesc{.type=type, .position=pos});
        }
    }

    // 同型の敵を別々のフェーズで制御するため、選択地点を独立したグループへ複製する。
    void DuplicateSpawner()
    {
        const auto& sourceGroup = groups.at(group);
        if (sourceGroup.kind != Enemy)
        {
            return;
        }
        const auto& src = desc.spawners.at(sourceGroup.spawnerIndex);
        SpawnerDesc copy{.type = src.type, .respawnDelaySec = src.respawnDelaySec};
        auto point = Current().Point();
        point.position.x += 1.f;
        size_t n = 1;
        do
        {
            copy.id = "Spawner" + std::to_string(n++);
        } while (std::ranges::any_of(desc.spawners, [&](const auto& s) { return s.id == copy.id; }));
        group = groups.size();
        groups.push_back({Enemy, copy.type, {}, desc.spawners.size()});
        desc.spawners.push_back(std::move(copy));
        Append(point);
    }

    void Duplicate()
    {
        if (groups.at(group).kind == Player)
        {
            return;
        }
        auto copy = Current().Snapshot();
        std::visit([](auto& item) { item.position.x += 1.f; }, copy);
        if (auto* p = std::get_if<PlacementDesc>(&copy))
        {
            p->captureId.clear();
            p->targetId.clear();
        }
        Append(std::move(copy));
    }

    void Delete()
    {
        auto& g = groups.at(group);
        if (g.kind == Player)
        {
            desc.player.reset();
        }
        else if (g.kind == Marker)
        {
            desc.markers.erase(desc.markers.begin()+index);
        }
        else if (g.kind == Enemy)
        {
            auto& points = desc.spawners.at(g.spawnerIndex).points;
            points.erase(points.begin()+index);
        }
        else
        {
            auto& items = Placements(g.kind);
            items.erase(items.begin()+index);
        }
        g.rows.erase(g.rows.begin()+index);
        for (size_t i=index; i<g.rows.size(); ++i)
        {
            g.rows[i].index = i;
        }
        selected = false;
    }

    bool Save(const DefinitionPaths& paths, const SceneLayoutDocument& document) const { return SaveSceneLayout(paths, document, desc); }

private:
    const SceneLayoutDesc* source;
    int nextId{1};

    std::vector<PlacementDesc>& Placements(Kind kind)
    {
        switch (kind)
        {
        case NPC: return desc.npcs;
        case Companion: return desc.companions;
        case Particle: return desc.particles;
        case Static: return desc.staticObjects;
        default: throw std::logic_error(toy::kit::gear::Tr("Expected placement list"));
        }
    }

    void Track(Value value, const Vector3* source, Group& g)
    {
        g.rows.push_back({std::move(value), source, nextId++, &desc, g.kind, g.rows.size(), g.spawnerIndex});
    }

    void Append(Value value)
    {
        auto& g = groups.at(group);
        if (g.kind == Marker)
        {
            auto& marker = std::get<MarkerDesc>(value);
            size_t n = 1;
            do
            {
                marker.id = "Marker" + std::to_string(n++);
            } while (desc.FindMarker(marker.id));
            desc.markers.push_back(marker);
        }
        else if (g.kind == Enemy)
        {
            desc.spawners.at(g.spawnerIndex).points.push_back(std::get<SpawnPointDesc>(value));
        }
        else if (g.kind == NPC)
        {
            auto& npc = std::get<PlacementDesc>(value);
            npc.targetId = desc.NextTargetId(npc.type);
            desc.npcs.push_back(npc);
        }
        else if (g.kind == Static && std::get<PlacementDesc>(value).type.starts_with("Object/"))
        {
            auto& item = std::get<PlacementDesc>(value);
            item.targetId = desc.NextTargetId(item.type);
            desc.staticObjects.push_back(item);
        }
        else if (g.kind == Player)
        {
            desc.player = std::get<PlacementDesc>(value);
        }
        else
        {
            Placements(g.kind).push_back(std::get<PlacementDesc>(value));
        }
        index = g.rows.size();
        Track(std::move(value), nullptr, g);
        selected = true;
    }
};

} // namespace toy::kit::gear

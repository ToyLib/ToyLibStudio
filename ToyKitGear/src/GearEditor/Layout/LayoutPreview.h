#pragma once

#include "LayoutDraft.h"
#include "KitScene/IScene.h"
#include <unordered_map>

namespace toy::kit::gear {

// 既存の配置の姿勢だけを一時変更する。種類の変更や生成・削除は再起動時に反映する。
class LayoutPreview
{
public:
    explicit LayoutPreview(IScene& scene) : owner(scene) {}

    void Restore(const Vector3* source)
    {
        auto entry = originals.extract(source);
        if (!entry.empty())
        {
            if (auto* target = owner.FindPreviewTarget(*source))
            {
                target->set(entry.mapped());
            }
        }
    }

    void RestoreAll()
    {
        while (!originals.empty())
        {
            Restore(originals.begin()->first);
        }
    }

    void Apply(const LayoutDraft::Row& row)
    {
        auto* p = row.Placement();
        if (!p || !row.source)
        {
            return;
        }
        auto* target = owner.FindPreviewTarget(*row.source);
        if (!target)
        {
            return;
        }

        const auto& initial = std::get<PlacementDesc>(row.initial);
        const auto& q = p->rotation;
        auto base = initial.rotation;
        const bool rotate = q != base;
        const bool move = p->position != initial.position || p->onTop != initial.onTop;
        if (!move && !rotate && p->scale == initial.scale)
        {
            Restore(row.source);
            return;
        }
        if (p->scale && (!std::isfinite(*p->scale) || *p->scale <= 0))
        {
            return;
        }
        if (!std::isfinite(q.LengthSq()) || q.LengthSq() == 0)
        {
            return;
        }

        auto t = originals.try_emplace(row.source, target->get()).first->second;
        if (move)
        {
            t.position = p->position;
        }
        if (rotate)
        {
            base.Conjugate();
            t.rotation = Quaternion::Concatenate(Quaternion::Concatenate(t.rotation, base), q);
        }
        if (p->scale != initial.scale && p->scale)
        {
            t.scale = *p->scale;
        }
        target->set(t);
        if (move && p->onTop && owner.SnapToTop(t.position, row.source))
        {
            target->set(t);
        }
    }

private:
    IScene& owner;
    std::unordered_map<const Vector3*, IScene::PreviewTransform> originals;
};

} // namespace toy::kit::gear

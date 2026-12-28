#pragma once

#include "Render/PostEffect.h"
#include "Render/FrameQueue.h"
#include <array>
#include "Render/SceneCaptureRequest.h"
#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace toy::render
{
enum class Pass { Capture, Queue, Shadow, Restore, Background, Sky, World, OverlayScreen,
                  Post, UI, Fade, Overlay, Present };
enum class Image { Screen, Depth, Scene, SceneDepth, Mid, Shadow, Capture, CaptureDepth, Invalid };
enum class Access { Sample, Clear, Preserve, Present };

// Frame-local indices, never GPU objects. Storage is reused on the next build.
class RenderGraph
{
public:
    using Id = size_t;
    static constexpr Id None{static_cast<Id>(-1)};
    struct Node
    {
        Pass pass;
        Id index, first, count;
        Image begin{Image::Invalid}, end{Image::Invalid};
        Image input{Image::Invalid};
    };
    struct Use { Id image; Access access; };
    struct Edge { Id from, to; Id image; };

    void Reset()
    {
        mCaptures.clear();
        mNodes.clear();
        mImages.clear();
        mUses.clear();
        mEdges.clear();
        mOrder.clear();
        mError.clear();
    }

    Id Register(Image kind, Id index = 0, bool imported = false)
    {
        mImages.push_back({kind, index, imported});
        return mImages.size() - 1;
    }

    Id Add(Pass pass, Id index = 0)
    {
        mNodes.push_back({pass, index, mUses.size(), 0});
        return mNodes.size() - 1;
    }

    void UseImage(Id image, Access access)
    {
        mUses.push_back({image, access});
        ++mNodes.back().count;
    }

    void After(Id node, Id prerequisite) { mEdges.push_back({prerequisite, node, None}); }

    std::span<const Use> Uses(const Node& node) const
    {
        return std::span<const Use>(mUses).subspan(node.first, node.count);
    }
    const auto& Order() const { return mOrder; }
    const auto& Edges() const { return mEdges; }
    const Node& Get(Id id) const { return mNodes.at(id); }
    const std::string& Error() const { return mError; }

    const PostEffectStage& Stage(Id index) const { return index == 0 ? mPost.stage0 : mPost.stage1; }

    bool Has(Image kind) const
    {
        return std::any_of(mImages.begin(), mImages.end(), [kind](auto& r) { return r.kind == kind; });
    }

    // キャプチャ、影、画面効果の有無からパスと画像の依存関係を作る。画面効果がなければ直接スクリーンに描く。
    bool Build(std::span<const SceneCaptureRequest> captures, bool shadows, bool sky,
               const PostEffectDesc& post, bool overlay)
    {
        Reset();
        mPost = post;
        const bool first = post.stage0.type != PostEffectType::None;
        const bool second = post.stage1.type != PostEffectType::None;
        const Id screen = Register(Image::Screen);
        const Id color = first || second ? Register(Image::Scene) : screen;
        const Id depth = Register(first || second ? Image::SceneDepth : Image::Depth);
        std::array<Id, kShadowMapCount> maps;
        for (int i = 0; i < kShadowMapCount; ++i)
        {
            maps[i] = Register(Image::Shadow, i, true);
        }
        auto shadowMaps = [&](Access access) {
            for (Id map : maps)
            {
                UseImage(map, access);
            }
        };

        Id previous = None;
        for (Id i = 0; i < captures.size(); ++i)
        {
            auto it = std::find_if(mCaptures.begin(), mCaptures.end(), [&](auto target) {
                return captures[target.request].rt == captures[i].rt;
            });
            // 同じ描画先への複数の要求には共通の画像 ID を使い、上書きの順序を追跡する。
            if (it == mCaptures.end())
            {
                mCaptures.push_back({i, Register(Image::Capture, i), Register(Image::CaptureDepth, i)});
                it = mCaptures.end() - 1;
            }
            Id capture = Add(Pass::Capture, i);
            if (previous != None)
            {
                After(capture, previous);
            }
            previous = capture;
            shadowMaps(Access::Sample);
            UseImage(it->color, Access::Clear);
            UseImage(it->depth, Access::Clear);
        }
        Id queue = Add(Pass::Queue);
        if (previous != None)
        {
            After(queue, previous);
        }
        if (shadows)
        {
            Id shadow = Add(Pass::Shadow);
            After(shadow, queue);
            shadowMaps(Access::Clear);
            queue = shadow;
        }
        Id restore = Add(Pass::Restore);
        After(restore, queue);
        auto scene = [&](Pass pass, Access access) {
            Id id = Add(pass);
            UseImage(color, access);
            UseImage(depth, access);
            return id;
        };
        After(scene(Pass::Background, Access::Clear), restore);
        if (sky)
        {
            scene(Pass::Sky, Access::Preserve);
        }
        scene(Pass::World, Access::Preserve);
        shadowMaps(Access::Sample);
        for (auto target : mCaptures)
        {
            UseImage(target.color, Access::Sample);
        }
        scene(Pass::OverlayScreen, Access::Preserve);
        Id input = color;
        for (Id stage = 0; stage < 2; ++stage)
        {
            if (!(stage == 0 ? first : second))
            {
                continue;
            }
            Add(Pass::Post, stage);
            UseImage(input, Access::Sample);
            input = stage == 0 && second ? Register(Image::Mid) : screen;
            UseImage(input, Access::Clear);
            if (input == screen)
            {
                UseImage(Register(Image::Depth), Access::Clear);
            }
        }
        for (Pass pass : {Pass::UI, Pass::Fade, Pass::Overlay})
        {
            if (pass == Pass::Overlay && !overlay)
            {
                continue;
            }
            Add(pass);
            UseImage(screen, Access::Preserve);
        }
        Add(Pass::Present);
        UseImage(screen, Access::Present);
        return Compile() && PlanColorScopes();
    }

    // 画像の読み書きからパス間の依存を導き、未定義の読み出しや循環のない実行順を求める。
    bool Compile()
    {
        mOrder.clear();
        mError.clear();
        // 再コンパイル時も明示的な順序指定は残し、画像から導いた依存だけを作り直す。
        std::erase_if(mEdges, [](Edge e) { return e.image != None; });
        for (auto& image : mImages)
        {
            image.writer = image.reader = image.last = None;
            image.presented = false;
        }
        mPrevious.resize(mUses.size());
        for (Id n = 0; n < mNodes.size(); ++n)
        {
            const auto& node = mNodes[n];
            for (Id u = node.first; u < node.first + node.count; ++u)
            {
                const auto [id, access] = mUses[u];
                if (id >= mImages.size())
                {
                    return Fail(n, id, "unknown image");
                }
                auto& state = mImages[id];
                if (state.last == n)
                {
                    return Fail(n, id, "conflicting uses");
                }
                if (state.presented)
                {
                    return Fail(n, id, "use after present");
                }
                if (access != Access::Clear && !state.imported && state.writer == None)
                {
                    return Fail(n, id, "undefined read");
                }
                state.last = n;
                if (state.writer != None)
                {
                    mEdges.push_back({state.writer, n, id});
                }
                // 同じ内容を読むパス同士には順序を付けず、次の書き込みまで読み手を連結しておく。
                if (access == Access::Sample)
                {
                    mPrevious[u] = {n, state.reader};
                    state.reader = u;
                    continue;
                }
                // An overwrite (or presentation) must follow every reader of the old version.
                for (Id r = state.reader; r != None; r = mPrevious[r].previous)
                {
                    mEdges.push_back({mPrevious[r].node, n, id});
                }
                state.reader = None;
                state.writer = n;
                state.presented = access == Access::Present;
            }
        }
        return Sort();
    }

    std::string Dump() const
    {
        std::string out;
        for (Id id : mOrder)
        {
            out += Label(id);
            if (mNodes[id].begin != Image::Invalid)
            {
                out += " begin";
            }
            for (auto [image, access] : Uses(mNodes[id]))
            {
                constexpr const char* names[] = {"sample", "clear", "preserve", "present"};
                out += " " + ImageLabel(image) + "=" + names[static_cast<int>(access)];
            }
            if (mNodes[id].end != Image::Invalid)
            {
                out += mNodes[id].end == Image::Screen ? " end:present" : " end:sample";
            }
            out += "\n";
        }
        for (auto [from, to, image] : mEdges)
        {
            out += Label(from) + " -> " + Label(to) + " " + ImageLabel(image) + "\n";
        }
        return out + mError;
    }

private:
    // Capture and Shadow are self-contained. Main color scopes extend across
    // consecutive preserving passes, including the external overlay.
    bool PlanColorScopes()
    {
        Id last = None;
        Id active = None;
        for (Id id : mOrder)
        {
            auto& node = mNodes[id];
            Id output = None;
            for (auto [image, access] : Uses(node))
            {
                const Image kind = mImages[image].kind;
                if (kind != Image::Screen && kind != Image::Scene && kind != Image::Mid)
                {
                    continue;
                }
                if (access == Access::Sample)
                {
                    node.input = kind;
                }
                if (access == Access::Clear)
                {
                    node.begin = kind;
                    output = image;
                }
                if (access == Access::Preserve)
                {
                    if (active != image)
                    {
                        return Fail(id, image, "disconnected attachment");
                    }
                    output = image;
                }
            }
            if (active != None && (active != output || node.begin != Image::Invalid))
            {
                mNodes[last].end = mImages[active].kind;
            }
            active = output;
            last = id;
        }
        return active == None || Fail(last, active, "unclosed attachment");
    }

    struct Resource
    {
        Image kind;
        Id index;
        bool imported;
        bool presented{};
        Id writer{None}, reader{None}, last{None};
    };
    struct Reader { Id node, previous; };
    PostEffectDesc mPost{};
    struct CaptureTarget { Id request, color, depth; };
    std::vector<CaptureTarget> mCaptures;
    std::vector<Node> mNodes;
    std::vector<Resource> mImages;
    std::vector<Use> mUses;
    std::vector<Reader> mPrevious;
    std::vector<Edge> mEdges;
    std::vector<Id> mOrder, mDegree;
    std::string mError;

public:
    static const char* Name(Pass pass)
    {
        constexpr const char* names[] = {"Capture","Queue","Shadow","Restore","Background","Sky",
            "World","OverlayScreen","Post","UI","Fade","Overlay","Present"};
        return names[static_cast<int>(pass)];
    }

private:
    std::string Label(Id id) const
    {
        const auto& node = mNodes[id];
        return std::string(Name(node.pass)) + "[" + std::to_string(node.index) + "]";
    }
    std::string ImageLabel(Id id) const
    {
        if (id == None)
        {
            return "order";
        }
        if (id >= mImages.size())
        {
            return "image " + std::to_string(id);
        }
        constexpr const char* names[] = {"Screen","Depth","Scene","SceneDepth","Mid","Shadow","Capture","CaptureDepth"};
        return std::string(names[static_cast<int>(mImages[id].kind)]) + "[" + std::to_string(mImages[id].index) + "]";
    }
    bool Fail(Id node, Id image, const char* reason)
    {
        mError = Label(node) + " " + ImageLabel(image) + " " + reason;
        mOrder.clear();
        return false;
    }
    bool Sort()
    {
        bool forward = true;
        for (const auto& edge : mEdges)
        {
            if (edge.from >= mNodes.size() || edge.to >= mNodes.size())
            {
                mError = "invalid pass dependency";
                return false;
            }
            if (edge.from >= edge.to)
            {
                forward = false;
            }
        }
        // Declaration order is already the stable topological order for forward edges.
        if (forward)
        {
            for (Id n = 0; n < mNodes.size(); ++n)
            {
                mOrder.push_back(n);
            }
            return true;
        }
        mDegree.assign(mNodes.size(), 0);
        for (const auto& edge : mEdges)
        {
            ++mDegree[edge.to];
        }
        while (mOrder.size() < mNodes.size())
        {
            auto ready = std::find(mDegree.begin(), mDegree.end(), 0);
            if (ready == mDegree.end())
            {
                for (auto e : mEdges)
                {
                    if (mDegree[e.from] != None && mDegree[e.to] != None)
                    {
                        return Fail(e.to, e.image, "dependency cycle");
                    }
                }
                return false;
            }
            Id id = ready - mDegree.begin();
            *ready = None;
            mOrder.push_back(id);
            for (auto e : mEdges)
            {
                if (e.from == id)
                {
                    --mDegree[e.to];
                }
            }
        }
        return true;
    }
};
}

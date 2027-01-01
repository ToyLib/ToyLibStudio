#include "KitCharacter/Behavior/CharacterBehavior.h"
#include <atomic>
#include "../../CharacterProfile.h"

namespace toy::kit::runtime {
namespace {
struct Scope
{
    bool& flag;
    bool previous;
    explicit Scope(bool& value) : flag(value), previous(value) { flag = true; }
    ~Scope() { flag = previous; }
};
}

const char* StatusName(ActionStatus status)
{
    constexpr const char* names[]{"Unknown","Running","Suspended","Completed","Cancelled","Failed"};
    return names[int(status)];
}

// 実行条件と使用チャネルの競合を調べ、要求が成立した段階で優先度の低い実行を中断する。
ActionResult ActionController::Request(Character& body, const ActionRequest& request, const char*& reason,
                                       const std::string& owner, ActionHandle& handle)
{
    TOY_PROFILE_SCOPE(request);
    handle = 0;
    if (dispatching)
    {
        reason = "inside Action callback";
        return ActionResult::Rejected;
    }
    const auto it = actions.find(request.id);
    if (it == actions.end())
    {
        reason = "not equipped";
        return ActionResult::Unavailable;
    }
    const auto& spec = it->second;
    if (!body.IsActive())
    {
        reason = "inactive";
    }
    else if (body.IsDefeated())
    {
        reason = "defeated";
    }
    else if (body.IsHitStopping() && !spec.allowDuringHitStop)
    {
        reason = "hit stop";
    }
    else if (!body.IsMovable() && !spec.allowWhileBusy)
    {
        reason = "movement locked";
    }
    else if (!spec.Executable())
    {
        reason = "missing service";
    }
    else if (spec.requiresInput && !request.input)
    {
        reason = "input required";
    }
    else
    {
        // 既存のアクションをすべて確認してから、終了や新規生成を行う。
        std::vector<ActionHandle> victims;
        for (const auto& [key, exec] : active)
        {
            if (exec.run.status != ActionStatus::Running)
            {
                continue;
            }
            if (exec.run.id == request.id)
            {
                reason = "already active";
                return ActionResult::Rejected;
            }
            const auto& other = actions.at(exec.run.id).policy;
            bool overlaps = std::ranges::any_of(spec.policy.channels, [&](const auto& channel) {
                return other.channels.contains(channel);
            });
            if (!overlaps)
            {
                continue;
            }
            if (!other.interruptible || other.priority >= spec.policy.priority)
            {
                reason = other.interruptible ? "channel busy" : "uninterruptible";
                return ActionResult::Rejected;
            }
            victims.push_back(key);
        }
        Scope guard(dispatching);
        if (spec.canStart && !spec.canStart(body, request))
        {
            reason = "precondition failed";
            return ActionResult::Rejected;
        }
        std::unique_ptr<ActionInstance> instance;
        if (spec.create)
        {
            instance = spec.create();
            if (!instance)
            {
                reason = "factory declined";
                return ActionResult::Rejected;
            }
        }
        else if (!spec.handler(body, request))
        {
            if (spec.preset == "Jump" && !body.IsGrounded())
            {
                reason = "not grounded";
            }
            else if (spec.preset == "FaceTarget")
            {
                reason = "no active target";
            }
            else
            {
                reason = "handler declined";
            }
            return ActionResult::Rejected;
        }
        // 中断対象はここまで保持する。新しい処理が開始を拒否した場合は、元のアクションを続行できる。
        auto preempt = [&] {
            for (auto victim : victims)
            {
                End(body, victim, ActionStatus::Cancelled, "Preempted");
            }
        };
        reason = "";
        if (!instance)
        {
            preempt();
            return ActionResult::Started;
        }
        static std::atomic<ActionHandle> next{1};
        handle = next.fetch_add(1, std::memory_order_relaxed);
        auto& exec = active[handle];
        exec.run = {handle, owner, request.id};
        exec.instance = std::move(instance);
        try
        {
            if (!exec.instance->TryStart(body, request))
            {
                active.erase(handle);
                handle = 0;
                reason = "start declined";
                return ActionResult::Rejected;
            }
        }
        catch (...)
        {
            // 開始処理に入った後の例外は実行履歴に失敗として残す。呼び出し側はハンドルで結果を照会できる。
            End(body, handle, ActionStatus::Failed, "Start failed");
            return ActionResult::Started;
        }
        preempt();
        reason = "";
        return ActionResult::Started;
    }
    return ActionResult::Rejected;
}

void ActionController::Flush(BehaviorContext& context)
{
    if (dispatching || deferred.empty())
    {
        return;
    }
    std::vector<std::pair<std::string, std::string>> batch;
    batch.swap(deferred);
    for (const auto& [owner, id] : batch)
    {
        if (context.owner == owner)
        {
            context.Request(id);
        }
    }
}

const ActionRun* ActionController::Find(ActionHandle handle, const std::string& owner) const
{
    if (auto it = active.find(handle); it != active.end())
    {
        return it->second.run.owner == owner ? &it->second.run : nullptr;
    }
    for (auto it = history.rbegin(); it != history.rend(); ++it)
    {
        if (it->handle == handle && it->owner == owner)
        {
            return &*it;
        }
    }
    return nullptr;
}

bool ActionController::Cancel(Character& body, ActionHandle handle, const std::string& owner)
{
    if (dispatching || !active.contains(handle) || !Find(handle, owner))
    {
        return false;
    }
    End(body, handle, ActionStatus::Cancelled, "Requested");
    return true;
}

void ActionController::End(Character& body, ActionHandle handle, ActionStatus status, const char* reason)
{
    auto node = active.extract(handle);
    if (node.empty())
    {
        return;
    }
    auto& exec = node.mapped();
    exec.run.status = status;
    exec.run.reason = reason;
    Scope guard(dispatching);
    // 終了時に破棄される防御結果を、この実行の履歴にだけ残す。
    if (status == ActionStatus::Completed)
    {
        exec.run.guardedTarget = exec.instance->GuardedTarget();
    }
    auto next = exec.instance->Finish(body, exec.run);
    if (!next.empty())
    {
        deferred.emplace_back(exec.run.owner, std::move(next));
    }
    if (history.size() >= 64)
    {
        history.pop_front();
    }
    history.push_back(std::move(exec.run));
}

void ActionController::Leave(Character& body, const std::string& owner, bool suspend, const char* reason)
{
    for (auto it = active.begin(); it != active.end();)
    {
        auto& run = (it++)->second.run;
        if (run.owner != owner)
        {
            continue;
        }
        if (suspend && actions.at(run.id).policy.resumeOnPop)
        {
            run.status = ActionStatus::Suspended;
        }
        else
        {
            End(body, run.handle, ActionStatus::Cancelled, reason);
        }
    }
    std::erase_if(deferred, [&](const auto& entry) { return entry.first == owner; });
}

void ActionController::Resume(const std::string& owner)
{
    for (auto& [key, exec] : active)
    {
        if (exec.run.owner == owner && exec.run.status == ActionStatus::Suspended)
        {
            exec.run.status = ActionStatus::Running;
        }
    }
}

void ActionController::Damaged(Character& body, bool lethal, bool guarded)
{
    damagePending = true;
    unguardedPending |= !guarded;
    deathPending |= lethal;
    // A hit can originate inside Start/Update/Finish. Never destroy the
    // executing instance while its callback still has a stack frame.
    if (!dispatching)
    {
        ResolveDamage(body);
    }
}

void ActionController::ResolveDamage(Character& body)
{
    if (!damagePending)
    {
        return;
    }
    damagePending = false;
    // 同一コールバック中の複数ヒットに通常被弾が含まれれば中断する。
    const bool guardedOnly = !unguardedPending;
    unguardedPending = false;
    if (deathPending)
    {
        deathPending = false;
        Stop(body, "Death");
        return;
    }
    for (auto it = active.begin(); it != active.end();)
    {
        const auto& run = (it++)->second.run;
        const auto& spec = actions.at(run.id);
        if (spec.policy.cancelOnDamage && !(guardedOnly && spec.argument == ActionArgument::Guard))
        {
            End(body, run.handle, ActionStatus::Cancelled, "Damage");
        }
    }
}

void ActionController::Update(Character& body, float dt)
{
    if (dispatching || dt <= 0)
    {
        return;
    }
    // Finish で開始した待ち時間は次の更新から進める。同一個体の全回避 ID で共有する。
    if (!body.IsHitStopping())
    {
        body.mDodgeCooldown.Update(dt);
    }
    ResolveDamage(body);
    if (body.IsDefeated())
    {
        Stop(body, "Death");
        return;
    }
    if (body.IsHitStopping())
    {
        return;
    }
    Scope guard(dispatching);
    for (auto it = active.begin(); it != active.end();)
    {
        auto& exec = (it++)->second;
        if (exec.run.status != ActionStatus::Running)
        {
            continue;
        }
        exec.run.elapsed += dt;
        ActionStatus status;
        const char* reason{};
        try
        {
            status = exec.instance->Update(body, dt);
            if (status == ActionStatus::Completed || status == ActionStatus::Failed)
            {
                reason = exec.instance->EndReason();
            }
        }
        catch (...)
        {
            status = ActionStatus::Failed;
        }
        if (damagePending)
        {
            const auto handle = exec.run.handle;
            ResolveDamage(body);
            it = active.upper_bound(handle);
            if (!active.contains(handle))
            {
                continue;
            }
        }
        if (status == ActionStatus::Running)
        {
            continue;
        }
        if (status != ActionStatus::Completed && status != ActionStatus::Cancelled)
        {
            status = ActionStatus::Failed;
        }
        const auto handle = exec.run.handle;
        End(body, handle, status, reason && *reason ? reason : StatusName(status));
        if (damagePending)
        {
            ResolveDamage(body);
            it = active.upper_bound(handle);
        }
    }
}

void ActionController::Stop(Character& body, const char* reason)
{
    while (!active.empty())
    {
        End(body, active.begin()->first, ActionStatus::Cancelled, reason);
    }
    deferred.clear();
}
} // namespace toy::kit::runtime

-- 戦闘中の Momotaro の入力を Action の要求に変換する。技を実行できるかは各 Action が判定する。
---@type StateBehavior
local MomotaroBattle = {}

-- 移動と対象選択を先に処理し、L2 の押下中だけ South・East・North を技の入力として扱う。
---@param ctx BehaviorContext
---@param input InputState
function MomotaroBattle:onInput(ctx, input)
    -- 入力はこのコールバックの間だけ有効。移動と対象切替には入力そのものを渡す。
    -- 移動・ジャンプ・対象切替は技と同じフレームでも受け付ける。
    ctx:request("ToyKit.Move", input)
    -- ロック中にキャンセルとジャンプが重なるときは解除を優先する。
    if input:pressed("West") and (input:down("L2") or not input:pressed("Cancel")) then
        ctx:request("ToyKit.Jump")
    end
    if input:pressed("L1") or input:pressed("R1") then
        ctx:request("ToyKit.SelectTarget", input)
    end

    -- L2 を押していないときのキャンセルはロック解除。
    if not input:down("L2") then
        if input:pressed("Cancel") then
            ctx:request("ToyKit.ReleaseTarget")
        end
        return
    end

    -- MP 不足などで要求が拒否されても、同じ入力で次の技に切り替えない。
    -- 同時押しでは回復、剣攻撃、火球の順に一つだけ選ぶ。
    if input:pressed("South") then
        ctx:request("OniTaiji.Momotaro.Heal")
    elseif input:pressed("East") then
        ctx:request("ToyKit.Melee")
    elseif input:pressed("North") then
        ctx:request("ToyKit.FireProjectile")
    end
end

return MomotaroBattle

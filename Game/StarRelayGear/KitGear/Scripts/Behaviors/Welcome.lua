-- 師匠が Greeting に入ると onEnter が一度だけ呼ばれ、その後は更新ごとに onTick が呼ばれます。
---@type StateBehavior
local Welcome = {}

---@param ctx BehaviorContext
function Welcome:onEnter(ctx)
    -- 巡回の途中で出迎えに切り替わったときも、まず足を止めます。
    ctx:request("ToyKit.Idle")
end

---@param ctx BehaviorContext
---@param dt number
function Welcome:onTick(ctx, dt)
    -- elapsed は Greeting に入ってからの秒数です。注視時間 duration の初期値は隣の Welcome.json にあります。
    -- 時間が過ぎると向きの更新をやめます。Waiting に戻る条件は Receptionist.json で決めます。
    if ctx:elapsed() < ctx:param("duration") then
        ctx:request("ToyKit.FaceTarget")
    end
end

return Welcome

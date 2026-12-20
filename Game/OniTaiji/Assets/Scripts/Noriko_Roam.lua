---@type StateBehavior
local Avoid = {}

-- 逃走時間と観察時間は、それぞれの動作に入る瞬間だけ抽選する。
local function duration(ctx, name)
    local min = ctx:param(name .. "DurationMin")
    local max = ctx:param(name .. "DurationMax")
    return min + math.random() * (max - min)
end

function Avoid:onEnter(ctx)
    self.mode = "waiting"
    ctx:request("ToyKit.Idle")
end

local function updateMode(self, ctx, distance)
    -- stopRange が 0 のときは至近距離でも逃走を止めない。
    local stop = ctx:param("stopRange")
    local tooClose = distance and stop > 0 and distance <= stop
    if not distance or distance > ctx:param("loseDistance") or tooClose then
        self.mode = "waiting"
        return
    end

    if self.mode == "waiting" then
        if ctx:canSee() then
            self.mode, self.left = "running", duration(ctx, "flee")
        end
        return
    end

    -- 走った後は必ず観察する。観察時間を過ぎても、相手が離れていればそのまま見守る。
    if self.left > 0 then return end
    if self.mode == "running" then
        self.mode, self.left = "watching", duration(ctx, "observe")
    elseif self.mode == "watching" and distance <= ctx:param("resumeFleeDistance") then
        self.mode, self.left = "running", duration(ctx, "flee")
    end
end

function Avoid:onTick(ctx, dt)
    local distance = ctx:distance()
    updateMode(self, ctx, distance)

    -- 巡回に戻れるのは待機中だけ。観察中はその場で相手の方を向く。
    if self.mode ~= "waiting" then self.left = self.left - dt end
    if self.mode == "running" then
        ctx:request("ToyKit.Flee")
    elseif self.mode == "waiting" and ctx:trait("hasPatrol") == 1 then
        ctx:request("ToyKit.Patrol")
    else
        ctx:request("ToyKit.Idle")
        if distance then ctx:request("ToyKit.FaceTarget") end
    end
end

return Avoid

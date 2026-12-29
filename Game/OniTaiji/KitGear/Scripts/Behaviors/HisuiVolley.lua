local Wait = require("ToyKit.Utilities.ActionWait")
local Volley = {}

-- 行動の完了と中断を同じ手順で扱い、空中戦の終了時だけ降下する。
function Volley.poll(self, ctx)
    if not self.action then return end
    if Wait.poll(ctx, self.action) then return "busy" end
    self.action = nil
    if self.air then
        self.air = false
        ctx:request("ToyKit.Land")
        return "landing"
    end
    return "melee"
end

-- 射程と再使用待ちの判断は敵・仲間それぞれの Behavior に残す。
function Volley.aim(self, ctx, dt, strafeSec)
    if self.glide > 0 then
        self.glide = self.glide - dt
        ctx:request("ToyKit.Glide", {x = self.side})
        return
    end
    ctx:request("ToyKit.Hover")
    local result, handle = ctx:request("OniTaiji.FeatherVolley")
    if result == "Started" then
        self.action = handle
    elseif not self.retry and ctx:request("OniTaiji.SeekVolleyPath", {x = self.side}) == "Started" then
        self.retry, self.glide = true, strafeSec - dt
    else
        ctx:request("ToyKit.Land")
    end
end

return Volley

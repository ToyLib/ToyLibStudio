-- 上から順に判定する。技の発動条件、MP、当たり判定はゲーム側で管理する。
function onInput(self)
    if self:down("L2") then
        if self:pressed("X") then return "heal" end
        if self:pressed("B") then return "slash" end
        if self:pressed("Y") then return "fire" end
    elseif self:pressed("B") then
        return "release"
    end
end

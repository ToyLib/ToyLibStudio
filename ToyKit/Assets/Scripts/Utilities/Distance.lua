-- ctx:distance() の nil と、leaderDistance の対象なしを示す負値に対応する。
local Distance = {}

function Distance.within(distance, radius)
    return distance ~= nil and distance >= 0 and distance <= radius
end

-- 境界値は適正距離に含める。
function Distance.band(distance, near, far)
    if not distance or distance < 0 then return nil end
    if distance < near then return "near" end
    if distance > far then return "far" end
    return "inside"
end

-- 追従開始距離と停止距離を分け、境界で歩行と待機が交互になるのを防ぐ。
function Distance.following(distance, moving, start, stop)
    return distance ~= nil and distance > (moving and stop or start)
end

return Distance

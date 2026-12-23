local VolleyHome = {}

function VolleyHome:onTick(ctx)
    if ctx.elapsed < 0.35 then return "Straight" end
    if ctx.elapsed < 0.55 then return "Stop" end
    return "Home"
end

return VolleyHome

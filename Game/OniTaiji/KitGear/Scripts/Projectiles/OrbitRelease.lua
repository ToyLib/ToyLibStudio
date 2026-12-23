local OrbitRelease = {}

function OrbitRelease:onTick(ctx)
    if ctx.elapsed < 0.75 then return "Orbit" end
    return "Release"
end

return OrbitRelease

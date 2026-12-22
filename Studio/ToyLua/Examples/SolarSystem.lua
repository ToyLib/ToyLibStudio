-- 太陽系 / Enter で地球と月にズーム、Space で一時停止
-- 大きさ・距離・公転速度は一画面で見やすいように調整しています。
screen(640, 360)

-- 名前、軌道半径、星の半径、角速度、開始角度、色 (RGB)
local planets = {
    {"水星",   2.1, 0.18, 1.60,  20, 184, 164, 150},
    {"金星",   3.0, 0.30, 1.05, 140, 255, 181,  83},
    {"地球",   4.2, 0.36, 0.70,  40,  50, 157, 255},
    {"火星",   5.4, 0.24, 0.49, 245, 255,  92,  64},
    {"木星",   6.6, 0.74, 0.26, 154, 244, 153, 100},
    {"土星",   8.0, 0.58, 0.18,  10, 249, 214, 137},
    {"天王星", 9.3, 0.43, 0.12, 310, 100, 231, 218},
    {"海王星",10.6, 0.41, 0.09,  72,  99, 109, 255}
}
for i, p in ipairs(planets) do palette(i, p[6], p[7], p[8]) end
palette(0,   5,   9,  25)  -- 夜空
palette(9,  40,  59,  92)  -- 軌道
palette(10, 99, 213, 179)  -- 陸地
palette(11,140, 167, 202)
palette(12,208, 216, 230)  -- 月
palette(13,178, 133,  88)
palette(14,255, 179,  36)  -- 太陽
palette(15,238, 246, 255)

-- 小さな線分をつないで、水平な円や傾いた環を描く
local function ring(x, z, radius, tilt, color)
    local n = radius < 1 and 24 or 56
    local a, b, c = x + radius * math.cos(tilt), radius * math.sin(tilt), z
    for i = 1, n do
        local angle = i * 2 * math.pi / n
        local dx = radius * math.cos(angle)
        local nx = x + dx * math.cos(tilt)
        local ny = dx * math.sin(tilt)
        local nz = z + radius * math.sin(angle)
        line3d(a, b, c, nx, ny, nz, color)
        a, b, c = nx, ny, nz
    end
end

local function moon(x, z, scale, t)
    local radius = 0.74 * scale
    local angle = 2.4 * t
    ring(x, z, radius, 0, 9)
    sphere(x + radius * math.cos(angle), 0, z + radius * math.sin(angle), 0.11 * scale, 12)
end

local function solar(t)
    sphere(0, 0, 0, 1.25, 14)
    for i, p in ipairs(planets) do
        local angle = math.rad(p[5]) + t * p[4]
        local x, z = p[2] * math.cos(angle), p[2] * math.sin(angle)
        ring(0, 0, p[2], 0, 9)
        sphere(x, 0, z, p[3], i)
        if i == 3 then moon(x, z, 1, t) end
        if i == 6 then
            ring(x, z, 0.82, 0.38, 13)
            ring(x, z, 0.90, 0.38, 6)
            ring(x, z, 0.98, 0.38, 13)
        end
    end
    for i, p in ipairs(planets) do
        local x = 25 + (i-1) * 75
        circlefill(x, 339, 4, i)
        text(x+10, 329, p[1], 15)
    end
end

-- 拡大時は小さな球を海に埋めて陸地と氷を表現し、地球だけを自転させる
local function earth(t)
    rotateY(t * 25)
    sphere(0, 0, 0, planets[3][3]*10, 3)
    sphere(0, 2.7, 0, 1.06, 15)
    sphere(-1.4, 1.4, 1.9, 1.12, 10)
    sphere(-0.7, 0.5, 2.6, 1.03, 10)
    sphere(-0.5, -0.5, 2.8, 0.86, 10)
    sphere(1.9, 1.3, 1.25, 1.24, 10)
    sphere(2.5, -0.4, 1.4, 0.87, 10)
    sphere(-1.7, 0, -2.0, 1.21, 10)
    sphere(0, 1.5, -2.4, 0.95, 10)
    rotateY(0)
    moon(0, 0, 10, t)
end

local t, last = 0, time()
local close, paused = false, false
while true do
    local k = inkey()
    if k == "enter" then close = not close end
    if k == "space" then paused = not paused end
    local now = time()
    if not paused then t = t + now - last end
    last = now
    cls(0)
    -- 星は毎回同じ位置に描く。中央は天体のために空けておく。
    for i = 1, 380 do
        local x, y = (i*137) % 640, (i*i*17 + i*53) % 360
        if y > 43 and y < 318 and ((x-320)/211)^2 + ((y-187)/139)^2 > 1 then
            pset(x, y, i%6 == 0 and 11 or 9)
        end
    end
    if close then
        camera(0, 8, 12)
        lookat(0, 0, 1.8)
        earth(t)
        text(20, 15, "地球と月", 15)
        text(20, 329, "ENTER  太陽系へ", 11)
    else
        camera(0, 12, 16.5)
        lookat(0, 0, 3.6)
        solar(t)
        text(20, 15, "太陽系", 15)
        text(100, 15, "ENTER  地球と月", 11)
    end
    text(475, 15, paused and "SPACE  再開" or "SPACE  一時停止", paused and 14 or 11)
    flip()
end

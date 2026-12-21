-- STAR PATROL / 星空シューティング
-- 左右キーで移動、スペースで開始・連射
-- 全3編隊を撃破しよう。敵の弾に当たると残機が減る。
local speed = 180      -- 自機の速さ（ピクセル/秒）
local interval = 0.16  -- 連射の間隔（秒）
local lives = 3
local waves = 3

screen(320, 240)
palette(0, 7, 10, 31)
palette(1, 24, 28, 73)
palette(3, 43, 61, 118)
palette(5, 98, 65, 167)
palette(9, 108, 131, 234)
palette(11, 72, 239, 240)
palette(12, 255, 84, 109)
palette(13, 255, 135, 194)
palette(14, 255, 212, 99)

-- 文字で描くドット絵。1文字は2×2ピクセル。
local ship = {
    "....o....",
    "...o#o...",
    "...o#o...",
    ".o.o+o.o.",
    ".ooooooo.",
    "oo#ooo#oo",
    "o..o.o..o"
}
local drone = {
    ".#.....#.",
    "..#####..",
    ".#######.",
    "##o###o##",
    "#########",
    ".#..+..#.",
    "#.......#"
}

local function sprite(rows, x, y, color)
    local colors = {["#"]=color, o=15, ["+"]=14}
    for j, row in ipairs(rows) do
        for i = 1, #row do
            local c = colors[row:sub(i, i)]
            if c then
                local a = x + i*2 - 11
                local b = y + j*2 - 9
                boxfill(a, b, a+1, b+1, c)
            end
        end
    end
end

-- 星は画面の下まで来たら上に戻す
local function sky(t)
    cls(0)
    circlefill(263, 153, 31, 1)
    circlefill(271, 148, 26, 0)
    ellipse(263, 153, 46, 7, 3)
    for i = 1, 75 do
        local x = (i*i*13 + i*17) % 320
        local y = (i*71 + t*(15 + i%3*24)) % 240
        pset(x, y, i%3 == 0 and 9 or 3)
    end
end

local mode = "ready"
local player, hp, score, wave
local cooldown, shield, fire, elapsed
local enemies, shots, bombs, sparks

local function formation()
    enemies, shots, bombs = {}, {}, {}
    elapsed, fire = 0, 1
    for row = 1, 3 do
        for col = 1, 7 do
            local x = 160 + (col-4)*36
            local y = 20 + row*24
            table.insert(enemies, {
                home=x, x=x, y=y, color=11+row
            })
        end
    end
end

local function reset()
    player, hp, score, wave = 160, lives, 0, 1
    cooldown, shield, sparks = 0, 0, {}
    formation()
end

local function burst(x, y, c)
    for i = 1, 8 do
        local angle = math.rad(i*45)
        table.insert(sparks, {
            x=x, y=y, dx=math.cos(angle)*55,
            dy=math.sin(angle)*55, life=0.24, color=c
        })
    end
end

-- dt は前のフレームからの経過秒数
local function update(dt)
    elapsed = elapsed + dt
    shield = shield - dt
    cooldown = cooldown - dt
    if key("left") then player = player - speed*dt end
    if key("right") then player = player + speed*dt end
    player = math.max(10, math.min(310, player))

    if key("space") and cooldown <= 0 then
        table.insert(shots, {x=player, y=205})
        cooldown = interval
    end

    -- 編隊を左右に揺らし、ランダムな敵が発射
    for _, e in ipairs(enemies) do
        e.x = e.home + 36*math.sin(elapsed*(1+wave*0.4))
    end
    fire = fire - dt
    if fire <= 0 then
        local e = enemies[math.random(#enemies)]
        table.insert(bombs, {x=e.x, y=e.y+8})
        fire = 0.85 - wave*0.15
    end

    -- 削除で番号がずれないように後ろから調べる
    for i = #shots, 1, -1 do
        local s = shots[i]
        s.y = s.y - 270*dt
        if s.y < 20 then
            table.remove(shots, i)
        else
            for j, e in ipairs(enemies) do
                if math.abs(e.x-s.x) < 10 and math.abs(e.y-s.y) < 10 then
                    burst(e.x, e.y, e.color)
                    table.remove(enemies, j)
                    table.remove(shots, i)
                    score = score + 100
                    break
                end
            end
        end
    end

    for i = #bombs, 1, -1 do
        local b = bombs[i]
        b.y = b.y + (80+wave*25)*dt
        if b.y > 240 then
            table.remove(bombs, i)
        elseif math.abs(b.x-player) < 9 and math.abs(b.y-215) < 8 then
            table.remove(bombs, i)
            if shield <= 0 then
                burst(player, 215, 14)
                hp = hp - 1
                shield = 1.5
            end
        end
    end

    for i = #sparks, 1, -1 do
        local p = sparks[i]
        p.x, p.y = p.x+p.dx*dt, p.y+p.dy*dt
        p.life = p.life - dt
        if p.life <= 0 then table.remove(sparks, i) end
    end

    if hp <= 0 then
        mode = "GAME OVER"
    elseif #enemies == 0 then
        if wave == waves then
            mode = "ALL CLEAR"
        else
            wave = wave + 1
            formation()
        end
    end
end

local function draw(t)
    sky(t)
    for _, e in ipairs(enemies) do
        sprite(drone, e.x, e.y, e.color)
    end
    for _, s in ipairs(shots) do
        boxfill(s.x-1, s.y-4, s.x+1, s.y+3, 11)
        line(s.x, s.y-4, s.x, s.y, 15)
    end
    for _, b in ipairs(bombs) do
        circlefill(b.x, b.y, 3, 12)
        circlefill(b.x, b.y, 1, 14)
    end
    for _, p in ipairs(sparks) do
        circlefill(p.x, p.y, 1, p.color)
    end
    if hp > 0 then
        line(player, 221, player, 226+math.sin(t*40)*2, 14)
        sprite(ship, player, 215, 11)
        if shield > 0 then circle(player, 215, 13, 11) end
    end

    boxfill(0, 0, 319, 21, 1)
    text(8, 1, string.format("SCORE %05d", score), 15)
    text(140, 1, "WAVE "..wave.."/"..waves, 11)
    text(258, 1, "LIFE "..hp, 14)

    if mode ~= "play" then
        boxfill(43, 121, 277, 183, 1)
        line(43, 121, 277, 121, 11)
        line(43, 183, 277, 183, 5)
        if mode == "ready" then
            text(108, 127, "STAR PATROL", 14)
            text(58, 153, "左右移動   SPACE 開始・連射", 15)
        else
            text(110, 127, mode, 14)
            text(82, 153, "ENTER でもう一度", 15)
        end
    end
end

reset()
local last = time()
while true do
    local now = time()
    local dt = math.min(now-last, 0.05)
    last = now
    if mode == "ready" then
        if key("space") then mode = "play" end
    elseif mode == "play" then
        update(dt)
    elseif key("enter") then
        reset()
        mode = "play"
    end
    draw(now)
    wait()
end

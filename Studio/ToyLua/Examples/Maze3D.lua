-- 3D迷路 / 矢印で水色の球を金色の旗へ
-- R でリセット。# は壁、. は通路
local maze = {
    "###########",
    "#...#....G#",
    "#.#.#.###.#",
    "#.#...#...#",
    "#.#####.#.#",
    "#...#...#.#",
    "###.#.#.###",
    "#...#.#...#",
    "#.###.#.#.#",
    "#S....#.#.#",
    "###########",
}

screen(400, 300)
palette(0, 12, 15, 35)
palette(1, 53, 60, 99)
palette(9, 125, 139, 245)
palette(11, 50, 255, 220)
palette(14, 255, 193, 47)
camera(0, 11.5, 4.5)
lookat(0, 0, 0)

local sx, sz, gx, gz
for z, row in ipairs(maze) do
    if row:find("S") then sx, sz = row:find("S"), z end
    if row:find("G") then gx, gz = row:find("G"), z end
end
local x, z, steps = sx, sz, 0
local trail = {}
local mid = (#maze + 1) / 2
local moves = {left={-1,0}, right={1,0}, up={0,-1}, down={0,1}}

while true do
    local k = inkey()
    local d = moves[k]
    if k == "r" then
        x, z, steps, trail = sx, sz, 0, {}
    elseif d and (x ~= gx or z ~= gz) then
        local nx, nz = x+d[1], z+d[2]
        if maze[nz]:sub(nx,nx) ~= "#" then
            trail[z*#maze+x] = true
            x, z, steps = nx, nz, steps+1
        end
    end

    cls(0)
    floor3d(#maze, 1)
    for row, cells in ipairs(maze) do
        for col = 1, #cells do
            local px, pz = col-mid, row-mid
            if cells:sub(col,col) == "#" then
                cube(px, 0.46, pz, 0.96, 9)
            elseif trail[row*#maze+col] then
                sphere(px, 0.08, pz, 0.10, 11)
            end
        end
    end

    -- ゴールの旗とプレイヤー
    local a, b = gx-mid, gz-mid
    line3d(a, 0, b, a, 1.6, b, 15)
    for i = 0, 10 do
        line3d(a, 1.6-i*0.06, b, a+0.65-i*0.045, 1.6-i*0.06, b, 14)
    end
    cube(a, 0.18, b, 0.46, 14)
    sphere(x-mid, 0.45, z-mid, 0.44, 11)

    text(12, 7, "MAZE 3D", 11)
    text(290, 7, "STEPS " .. steps, 15)
    if x == gx and z == gz then
        boxfill(121, 128, 279, 171, 0)
        box(121, 128, 279, 171, 14)
        text(158, 140, "CLEAR!", 14)
    end
    text(12, 276, "R: RESET", 15)
    flip()
end

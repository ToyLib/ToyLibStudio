local module = require("Counter")
assert(module == require("Counter") and module.count == 0)
module.count = 1
function traversal() require("../Counter") end
function cycle() require("Circular") end
function missing() require("NoSuchModule") end

local elapsed = 0

function update(dt)
    elapsed = elapsed + dt
end

function check()
    assert(elapsed == 0.25)
    print("progress", 100, "%")
end

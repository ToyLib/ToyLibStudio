local elapsed = 0

function update(dt)
    elapsed = elapsed + dt
end

function check()
    assert(elapsed == 0.25)
    print("progress", 100, "%")
end

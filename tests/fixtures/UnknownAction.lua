function onStart(self)
    assert(self.pressed and self.jump and self.distanceToTarget)
    assert(not self.game.fireBall and not self.hitStop and not self.playSound)
end

function onInput(self)
    return "fier"
end

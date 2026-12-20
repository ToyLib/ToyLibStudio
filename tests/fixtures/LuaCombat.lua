-- 同じ関数を現行の名前と廃止した呼び出し方で比較する。
function onFire(self, legacy)
    if legacy == 1 then
        self:spawnProjectile("FireBall", 40, 9)
    else
        self.game:spawnProjectile("FireBall", 40, 9)
    end
end

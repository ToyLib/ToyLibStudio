-- 星の受け渡し範囲に入るたびに、師匠がプレイヤーを見続ける秒数を指定する。
function onWelcome(self)
    self.game:watchCourier(1.5)
end

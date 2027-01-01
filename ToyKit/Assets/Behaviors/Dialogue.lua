-- NPC の会話開始時の姿勢を整える。台詞の進行はシナリオ側に任せる。
---@type StateBehavior
local Talk = {}

-- Dialogue は Roam の上に Push される。会話に入った瞬間に足を止め、相手に向き直る。
-- 終了時の Pop は StateGraph が行うので、ここで Roam を初期化し直さない。
function Talk:onEnter(ctx)
    ctx:request("ToyKit.Idle")
    ctx:request("ToyKit.FaceTarget")
    if ctx:param("playTalkMotion") == 0 then return end
    local result, handle = ctx:request("ToyKit.PlayMotion", {name = "talk"})
    if result == "Started" then self.talk = handle end
end

function Talk:onExit(ctx)
    if self.talk then
        ctx:cancel(self.talk)
        self.talk = nil
    end
end

return Talk

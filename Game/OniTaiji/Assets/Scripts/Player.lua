-- 各モジュールの関数を LuaBehavior のコールバックに登録する。
local input = require("PlayerInput")
onInput = input.onInput

local combat = require("PlayerCombat")
onAttack = combat.onAttack
onMpRegen = combat.onMpRegen

local effects = require("PlayerEffects")
onAttackActive = effects.onAttackActive
onAttackHit = effects.onAttackHit
onAttackReceived = effects.onAttackReceived
onDefeated = effects.onDefeated
onSlash = effects.onSlash
onHealCast = effects.onHealCast
onFireCast = effects.onFireCast
onProjectileHit = effects.onProjectileHit
onFire = effects.onFire
onHeal = effects.onHeal

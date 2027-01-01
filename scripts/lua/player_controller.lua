-- scripts/lua/player_controller.lua
-- Controls the player sphere using tessel.input and reflected Transform/Light fields.

local MOVE_SPEED = 11.5
local DASH_MULT = 2.4
local DASH_DURATION = 0.20
local DASH_COOLDOWN = 0.95
local ARENA_LIMIT = 13.5

local dash_timer = 0.0
local dash_cd = 0.0

function on_init(entity)
    dash_timer = 0.0
    dash_cd = 0.0
end

function on_update(entity, dt)
    if tessel.state.get_number("lua.lives", 3) <= 0 then
        return
    end
    if tessel.input.ui_captures_keyboard() then
        return
    end

    if dash_timer > 0.0 then dash_timer = math.max(0.0, dash_timer - dt) end
    if dash_cd > 0.0 then dash_cd = math.max(0.0, dash_cd - dt) end

    local mx = 0.0
    local mz = 0.0
    if tessel.input.is_key_down(tessel.Key.A) or tessel.input.is_key_down(tessel.Key.Left) then mx = mx - 1.0 end
    if tessel.input.is_key_down(tessel.Key.D) or tessel.input.is_key_down(tessel.Key.Right) then mx = mx + 1.0 end
    if tessel.input.is_key_down(tessel.Key.W) or tessel.input.is_key_down(tessel.Key.Up) then mz = mz - 1.0 end
    if tessel.input.is_key_down(tessel.Key.S) or tessel.input.is_key_down(tessel.Key.Down) then mz = mz + 1.0 end

    if tessel.input.is_key_triggered(tessel.Key.Space) and dash_cd <= 0.0 then
        dash_timer = DASH_DURATION
        dash_cd = DASH_COOLDOWN
        local tc = entity:get_component("TransformComponent")
        if tc then
            tessel.fx.emit_particles(tc.Position, 16, Vec4(0.25, 0.95, 1.0, 1.0), 7.0, 0.35)
        end
    end

    local tc = entity:get_component("TransformComponent")
    if not tc then return end

    local len = math.sqrt(mx * mx + mz * mz)
    if len > 0.001 then
        local speed = MOVE_SPEED * (dash_timer > 0.0 and DASH_MULT or 1.0)
        local p = tc.Position + Vec3((mx / len) * speed * dt, 0.0, (mz / len) * speed * dt)
        local cx = math.max(-ARENA_LIMIT, math.min(ARENA_LIMIT, p.x))
        local cz = math.max(-ARENA_LIMIT, math.min(ARENA_LIMIT, p.z))
        tc.Position = Vec3(cx, 0.9, cz)
    end

    local light = entity:get_component("PointLightComponent")
    if light then
        if dash_timer > 0.0 then
            light.Color = Vec4(0.55, 1.0, 1.0, 7.5)
            light.Radius = 18.0
        else
            light.Color = Vec4(0.18, 0.92, 1.0, 4.2)
            light.Radius = 14.0
        end
    end
end

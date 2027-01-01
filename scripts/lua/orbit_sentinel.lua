-- scripts/lua/orbit_sentinel.lua
-- Drives each orbiting red hazard cube using reflected TransformComponent methods.

local radius = 7.0
local speed = 1.1
local angle = 0.0

function on_init(entity)
    local key = "sentinel." .. entity:name()
    radius = tessel.state.get_number(key .. ".radius", 7.0)
    speed = tessel.state.get_number(key .. ".speed", 1.1)
    angle = tessel.state.get_number(key .. ".angle", 0.0)
end

function on_update(entity, dt)
    angle = angle + speed * dt
    local tc = entity:get_component("TransformComponent")
    if not tc then return end

    tc.Position = Vec3(math.cos(angle) * radius, 0.95, math.sin(angle) * radius)
    tc:rotate_euler(Vec3(32.0 * dt, 85.0 * dt, 0.0))
end

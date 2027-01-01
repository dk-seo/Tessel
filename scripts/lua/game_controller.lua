-- scripts/lua/game_controller.lua
-- Spawns the Lua Orbital Collector arena and manages scoring, orbs, and hazards.

local score = 0
local lives = 3
local streak = 0
local invuln = 0.0
local time_acc = 0.0
local orb_index = 1

local orb_positions = {
    Vec3( 8.5, 1.1, -7.0),
    Vec3(-9.0, 1.1, -6.5),
    Vec3(-8.0, 1.1,  8.0),
    Vec3( 9.5, 1.1,  7.5),
    Vec3( 0.0, 1.1, -11.5),
    Vec3(11.5, 1.1,  0.0),
}

local function spawn_mesh(name, tag, mesh, mat, pos, scale, rot)
    local e = tessel.world.create_entity(name, tag)
    local tc = e:add_component("TransformComponent")
    tc.Position = pos
    tc.Scale = scale
    if rot then
        tc.Rotation = rot
    end
    local mr = e:add_component("MeshRendererComponent")
    mr.Mesh = mesh
    mr.Material = mat
    return e, tc
end

local function publish_state(status)
    tessel.state.set_number("lua.score", score)
    tessel.state.set_number("lua.lives", lives)
    tessel.state.set_number("lua.streak", streak)
    if status then
        tessel.state.set_string("lua.status", status)
    end
end

local function move_orb_next()
    local orb = tessel.world.find_by_name("LuaOrb")
    if not orb then return end
    orb_index = (orb_index % #orb_positions) + 1
    local tc = orb:get_component("TransformComponent")
    tc.Position = orb_positions[orb_index]
end

function on_init(entity)
    score = 0
    lives = 3
    streak = 0
    invuln = 0.0
    time_acc = 0.0
    orb_index = 1

    -- Only spawn arena once (on initial load, not on hot-reload if already built)
    if not tessel.world.find_by_name("LuaArenaFloor") then
        spawn_mesh("LuaArenaFloor", "Floor", "Cube", "FloorGrid",
            Vec3(0.0, -0.5, 0.0), Vec3(30.0, 1.0, 30.0))

        spawn_mesh("LuaWallN", "Wall", "Cube", "WallSlate", Vec3(0.0, 0.8, -15.0), Vec3(31.0, 1.6, 1.0))
        spawn_mesh("LuaWallS", "Wall", "Cube", "WallSlate", Vec3(0.0, 0.8,  15.0), Vec3(31.0, 1.6, 1.0))
        spawn_mesh("LuaWallW", "Wall", "Cube", "WallSlate", Vec3(-15.0, 0.8, 0.0), Vec3(1.0, 1.6, 31.0))
        spawn_mesh("LuaWallE", "Wall", "Cube", "WallSlate", Vec3( 15.0, 0.8, 0.0), Vec3(1.0, 1.6, 31.0))

        local beacon = spawn_mesh("LuaBeacon", "Beacon", "Torus", "AccretionOrange",
            Vec3(0.0, 2.0, 0.0), Vec3(3.4, 3.4, 3.4), Vec3(22.0, 0.0, 14.0))
        local bl = beacon:add_component("PointLightComponent")
        bl.Color = Vec4(1.0, 0.55, 0.18, 5.2)
        bl.Radius = 20.0

        local player = spawn_mesh("LuaPlayer", "Player", "Sphere", "PlayerCyan",
            Vec3(0.0, 0.9, 10.5), Vec3(1.3, 1.3, 1.3))
        player:add_component("BoxColliderComponent")
        local pl = player:add_component("PointLightComponent")
        pl.Color = Vec4(0.18, 0.92, 1.0, 4.2)
        pl.Radius = 14.0
        pl.Offset = Vec3(0.0, 0.8, 0.0)
        player:attach_script("lua/player_controller.lua")

        for i = 1, 4 do
            local name = "LuaSentinel_" .. i
            local radius = (i % 2 == 0) and 6.2 or 9.8
            local speed = (i % 2 == 0) and 1.35 or -0.95
            local angle = (i - 1) * (math.pi * 0.5)
            tessel.state.set_number("sentinel." .. name .. ".radius", radius)
            tessel.state.set_number("sentinel." .. name .. ".speed", speed)
            tessel.state.set_number("sentinel." .. name .. ".angle", angle)

            local sentinel = spawn_mesh(name, "Hazard", "Cube", "HazardRed",
                Vec3(math.cos(angle) * radius, 0.95, math.sin(angle) * radius),
                Vec3(1.25, 1.25, 1.25))
            sentinel:add_component("BoxColliderComponent")
            local sl = sentinel:add_component("PointLightComponent")
            sl.Color = Vec4(1.0, 0.2, 0.25, 2.8)
            sl.Radius = 9.0
            sentinel:attach_script("lua/orbit_sentinel.lua")
        end

        local orb = spawn_mesh("LuaOrb", "Orb", "Sphere", "GoldOrb",
            orb_positions[orb_index], Vec3(1.05, 1.05, 1.05))
        local ol = orb:add_component("PointLightComponent")
        ol.Color = Vec4(1.0, 0.85, 0.2, 4.5)
        ol.Radius = 12.0
    end

    publish_state("Orbital Collector active! Collect gold orbs.")
end

function on_update(entity, dt)
    time_acc = time_acc + dt
    if invuln > 0.0 then
        invuln = math.max(0.0, invuln - dt)
    end

    local beacon = tessel.world.find_by_name("LuaBeacon")
    if beacon then
        beacon:get_component("TransformComponent"):rotate_euler(Vec3(0.0, 52.0 * dt, 18.0 * dt))
    end

    local orb = tessel.world.find_by_name("LuaOrb")
    local player = tessel.world.find_by_name("LuaPlayer")
    if not orb or not player then return end

    local orb_tc = orb:get_component("TransformComponent")
    local op = orb_tc.Position
    orb_tc.Position = Vec3(op.x, 1.15 + math.sin(time_acc * 4.0) * 0.3, op.z)

    local pp = player:get_component("TransformComponent").Position

    -- Collect orb check
    local dx = pp.x - op.x
    local dz = pp.z - op.z
    if math.sqrt(dx * dx + dz * dz) < 1.75 then
        streak = streak + 1
        score = score + 100 * math.min(streak, 5)
        tessel.fx.emit_particles(op, 22, Vec4(1.0, 0.86, 0.25, 1.0), 7.5, 0.55)
        tessel.events.emit("lua_score", score, "orb")
        move_orb_next()
        publish_state("Orb collected! Streak x" .. streak)
    end

    -- Sentinel collision check
    if invuln <= 0.0 and lives > 0 then
        local hazards = tessel.world.find_by_tag("Hazard")
        for _, h in ipairs(hazards) do
            local hp = h:get_component("TransformComponent").Position
            local hx = pp.x - hp.x
            local hz = pp.z - hp.z
            if math.sqrt(hx * hx + hz * hz) < 1.45 then
                lives = math.max(0, lives - 1)
                streak = 0
                invuln = 1.5
                tessel.fx.emit_particles(pp, 26, Vec4(1.0, 0.22, 0.22, 1.0), 8.5, 0.6)
                if lives == 0 then
                    publish_state("Game Over! Press R to restart.")
                else
                    publish_state("Sentinel hit! Lives left: " .. lives)
                end
                break
            end
        end
    end
end

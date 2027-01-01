# scripts/python/game_controller.py
# Spawns the Python Cyber Grid arena and manages waves, crystals, and patrol drones.

import math
import tessel

score = 0
lives = 3
wave = 1
crystals_collected = 0
invuln = 0.0
time_acc = 0.0
crystal_idx = 0

CRYSTAL_SPOTS = [
    tessel.Vec3(-9.0, 1.15, -9.5),
    tessel.Vec3( 9.5, 1.15, -5.0),
    tessel.Vec3(-8.5, 1.15,  1.5),
    tessel.Vec3( 9.0, 1.15,  6.5),
    tessel.Vec3( 0.0, 1.15, -11.0),
    tessel.Vec3(-3.0, 1.15,  9.5),
]


def spawn_mesh(name, tag, mesh, material, pos, scale, rot=None):
    e = tessel.world.create_entity(name, tag)
    tc = e.add_component("TransformComponent")
    tc.Position = pos
    tc.Scale = scale
    if rot is not None:
        tc.Rotation = rot
    mr = e.add_component("MeshRendererComponent")
    mr.Mesh = mesh
    mr.Material = material
    return e, tc


def publish_state(status=None):
    tessel.state.set_number("py.score", score)
    tessel.state.set_number("py.lives", lives)
    tessel.state.set_number("py.wave", wave)
    if status is not None:
        tessel.state.set_string("py.status", status)


def next_crystal():
    global crystal_idx
    crystal = tessel.world.find_by_name("PyCrystal")
    if crystal is None:
        return
    crystal_idx = (crystal_idx + 1) % len(CRYSTAL_SPOTS)
    crystal.get_component("TransformComponent").Position = CRYSTAL_SPOTS[crystal_idx]


def on_init(entity):
    global score, lives, wave, crystals_collected, invuln, time_acc, crystal_idx
    score = 0
    lives = 3
    wave = 1
    crystals_collected = 0
    invuln = 0.0
    time_acc = 0.0
    crystal_idx = 0

    if tessel.world.find_by_name("PyGridFloor") is None:
        spawn_mesh("PyGridFloor", "Floor", "Cube", "FloorGrid",
                   tessel.Vec3(0.0, -0.5, 0.0), tessel.Vec3(30.0, 1.0, 30.0))

        spawn_mesh("PyWallN", "Wall", "Cube", "WallSlate", tessel.Vec3(0.0, 0.8, -15.0), tessel.Vec3(31.0, 1.6, 1.0))
        spawn_mesh("PyWallS", "Wall", "Cube", "WallSlate", tessel.Vec3(0.0, 0.8,  15.0), tessel.Vec3(31.0, 1.6, 1.0))
        spawn_mesh("PyWallW", "Wall", "Cube", "WallSlate", tessel.Vec3(-15.0, 0.8, 0.0), tessel.Vec3(1.0, 1.6, 31.0))
        spawn_mesh("PyWallE", "Wall", "Cube", "WallSlate", tessel.Vec3( 15.0, 0.8, 0.0), tessel.Vec3(1.0, 1.6, 31.0))

        pylon, _ = spawn_mesh("PyCenterPylon", "Pylon", "Cylinder", "StonePillar",
                              tessel.Vec3(0.0, 2.6, 0.0), tessel.Vec3(1.4, 5.2, 1.4))
        pyl_light = pylon.add_component("PointLightComponent")
        pyl_light.Color = tessel.Vec4(0.35, 0.72, 1.0, 5.0)
        pyl_light.Radius = 18.0
        pyl_light.Offset = tessel.Vec3(0.0, 2.6, 0.0)

        player, _ = spawn_mesh("PyPlayer", "Player", "Sphere", "PlayerCyan",
                               tessel.Vec3(0.0, 0.9, 11.5), tessel.Vec3(1.25, 1.25, 1.25))
        player.add_component("BoxColliderComponent")
        pl = player.add_component("PointLightComponent")
        pl.Color = tessel.Vec4(0.25, 1.0, 0.82, 4.5)
        pl.Radius = 14.0
        pl.Offset = tessel.Vec3(0.0, 0.8, 0.0)
        player.attach_script("python/player_controller.py")

        lane_zs = [-8.0, -3.5, 3.5, 8.0]
        for idx, z_pos in enumerate(lane_zs):
            name = f"PyDrone_{idx}"
            tessel.state.set_number(f"drone.{name}.z", z_pos)
            tessel.state.set_number(f"drone.{name}.phase", idx * 1.45)
            tessel.state.set_number(f"drone.{name}.speed", 1.15 + 0.25 * idx)

            drone, _ = spawn_mesh(name, "Hazard", "Cube", "HazardRed",
                                  tessel.Vec3(0.0, 0.95, z_pos), tessel.Vec3(1.45, 1.1, 1.15))
            drone.add_component("BoxColliderComponent")
            dl = drone.add_component("PointLightComponent")
            dl.Color = tessel.Vec4(1.0, 0.28, 0.18, 2.8)
            dl.Radius = 9.5
            drone.attach_script("python/patrol_drone.py")

        crystal, _ = spawn_mesh("PyCrystal", "Crystal", "Sphere", "GoldOrb",
                                CRYSTAL_SPOTS[crystal_idx], tessel.Vec3(1.0, 1.35, 1.0))
        cl = crystal.add_component("PointLightComponent")
        cl.Color = tessel.Vec4(1.0, 0.88, 0.22, 4.8)
        cl.Radius = 12.5

    publish_state("Cyber Grid active! Dodge patrol drones & gather crystals.")


def on_update(entity, dt):
    global score, lives, wave, crystals_collected, invuln, time_acc
    time_acc += dt
    if invuln > 0.0:
        invuln = max(0.0, invuln - dt)

    pylon = tessel.world.find_by_name("PyCenterPylon")
    if pylon is not None:
        pylon.get_component("TransformComponent").rotate_euler(tessel.Vec3(0.0, 40.0 * dt, 0.0))

    player = tessel.world.find_by_name("PyPlayer")
    crystal = tessel.world.find_by_name("PyCrystal")
    if player is None or crystal is None:
        return

    ctc = crystal.get_component("TransformComponent")
    cp = ctc.Position
    ctc.Position = tessel.Vec3(cp.x, 1.2 + math.sin(time_acc * 3.8) * 0.35, cp.z)
    ctc.rotate_euler(tessel.Vec3(0.0, 95.0 * dt, 0.0))

    pp = player.get_component("TransformComponent").Position

    # Crystal collection check
    if math.hypot(pp.x - cp.x, pp.z - cp.z) < 1.8:
        crystals_collected += 1
        score += 150 * wave
        if crystals_collected % 4 == 0:
            wave += 1
            tessel.state.set_number("py.wave", wave)
        tessel.fx.emit_particles(cp, 24, tessel.Vec4(1.0, 0.88, 0.22, 1.0))
        tessel.events.emit("py_score", score, "crystal")
        next_crystal()
        publish_state(f"Crystal synced! Wave {wave} | Total: {score}")

    # Drone collision check
    if invuln <= 0.0 and lives > 0:
        for drone in tessel.world.find_by_tag("Hazard"):
            dp = drone.get_component("TransformComponent").Position
            if math.hypot(pp.x - dp.x, pp.z - dp.z) < 1.45:
                lives = max(0, lives - 1)
                invuln = 1.5
                tessel.fx.emit_particles(pp, 26, tessel.Vec4(1.0, 0.24, 0.2, 1.0))
                if lives == 0:
                    publish_state("System Offline! Press R to restart.")
                else:
                    publish_state(f"Drone collision! Integrity: {lives} left")
                break

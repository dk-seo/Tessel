# scripts/python/patrol_drone.py
# Sweeps each patrol drone back and forth across its lane.

import math
import tessel

lane_z = 0.0
phase = 0.0
base_speed = 1.2
LANE_HALF_WIDTH = 12.2


def on_init(entity):
    global lane_z, phase, base_speed
    name = entity.name()
    lane_z = tessel.state.get_number(f"drone.{name}.z", 0.0)
    phase = tessel.state.get_number(f"drone.{name}.phase", 0.0)
    base_speed = tessel.state.get_number(f"drone.{name}.speed", 1.2)


def on_update(entity, dt):
    global phase
    wave = tessel.state.get_number("py.wave", 1.0)
    phase += base_speed * (1.0 + 0.12 * (wave - 1.0)) * dt

    tc = entity.get_component("TransformComponent")
    if tc is not None:
        tc.Position = tessel.Vec3(math.sin(phase) * LANE_HALF_WIDTH, 0.95, lane_z)
        tc.rotate_euler(tessel.Vec3(0.0, 110.0 * dt, 0.0))

    dl = entity.get_component("PointLightComponent")
    if dl is not None:
        dl.Radius = 9.0 + math.sin(phase * 3.0) * 1.8

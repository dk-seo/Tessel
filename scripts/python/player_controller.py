# scripts/python/player_controller.py
# Moves PyPlayer using tessel.input and reflected TransformComponent / PointLightComponent.

import math
import tessel

MOVE_SPEED = 11.8
DASH_MULT = 2.5
DASH_DURATION = 0.20
DASH_COOLDOWN = 0.90
ARENA_LIMIT = 13.5

dash_timer = 0.0
dash_cd = 0.0


def on_init(entity):
    global dash_timer, dash_cd
    dash_timer = 0.0
    dash_cd = 0.0


def on_update(entity, dt):
    global dash_timer, dash_cd
    if tessel.state.get_number("py.lives", 3) <= 0:
        return
    if tessel.input.ui_captures_keyboard():
        return

    if dash_timer > 0.0:
        dash_timer = max(0.0, dash_timer - dt)
    if dash_cd > 0.0:
        dash_cd = max(0.0, dash_cd - dt)

    mx = 0.0
    mz = 0.0
    if tessel.input.is_key_down(tessel.Key.A) or tessel.input.is_key_down(tessel.Key.Left):
        mx -= 1.0
    if tessel.input.is_key_down(tessel.Key.D) or tessel.input.is_key_down(tessel.Key.Right):
        mx += 1.0
    if tessel.input.is_key_down(tessel.Key.W) or tessel.input.is_key_down(tessel.Key.Up):
        mz -= 1.0
    if tessel.input.is_key_down(tessel.Key.S) or tessel.input.is_key_down(tessel.Key.Down):
        mz += 1.0

    tc = entity.get_component("TransformComponent")
    if tc is None:
        return

    if tessel.input.is_key_triggered(tessel.Key.Space) and dash_cd <= 0.0:
        dash_timer = DASH_DURATION
        dash_cd = DASH_COOLDOWN
        tessel.fx.emit_particles(tc.Position, 16, tessel.Vec4(0.3, 1.0, 0.85, 1.0))

    mag = math.hypot(mx, mz)
    if mag > 0.001:
        speed = MOVE_SPEED * (DASH_MULT if dash_timer > 0.0 else 1.0)
        p = tc.Position + tessel.Vec3((mx / mag) * speed * dt, 0.0, (mz / mag) * speed * dt)
        cx = max(-ARENA_LIMIT, min(ARENA_LIMIT, p.x))
        cz = max(-ARENA_LIMIT, min(ARENA_LIMIT, p.z))
        tc.Position = tessel.Vec3(cx, 0.9, cz)

    pl = entity.get_component("PointLightComponent")
    if pl is not None:
        if dash_timer > 0.0:
            pl.Color = tessel.Vec4(0.65, 1.0, 0.95, 8.0)
            pl.Radius = 18.0
        else:
            pl.Color = tessel.Vec4(0.25, 1.0, 0.82, 4.5)
            pl.Radius = 14.0

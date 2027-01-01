# Lua 5.4 Sample Game — Orbital Collector

A complete, modular 3D arcade sample game written in **Lua 5.4** and executed by Tessel's `ScriptComponent` + `TypeRegistry` v2 automatic reflection bridge.

## Script Layout

| File | Attached Entity | Role |
| :--- | :--- | :--- |
| `game_controller.lua` | `LuaGameController` | Builds the arena, central pulsing beacon, player, 4 orbiting sentinel cubes, and collectible orb. Runs collision, scoring, lives, invulnerability, and particle bursts. |
| `player_controller.lua` | `LuaPlayer` | Reads `tessel.input` (`WASD`/Arrows + `Space` dash), moves and clamps the player inside the arena, and shifts the player's `PointLightComponent` color while dashing. |
| `orbit_sentinel.lua` | `LuaSentinel_0..3` | Reads its orbit parameters from `tessel.state`, orbits the center beacon, and calls reflected `TransformComponent:rotate_euler()` every fixed step. |

## Try Live Hot-Reload (`F10`)

1. Run `./build/Tessel --sample lua`.
2. Open `orbit_sentinel.lua` and double the rotation speed or change `orb` light color in `game_controller.lua`.
3. Press **`F10`** (or **Engine → Reload Scripts**) — Tessel reloads the updated Lua code into a fresh sandboxed `_ENV` without restarting the engine!

## Key Reflection Gotcha

`TransformComponent.Position` returns a **value copy** `Vec3`. Write back the whole vector:

```lua
-- Good: assigns a new Vec3 through __newindex
tc.Position = tc.Position + Vec3(1, 0, 0) * dt

-- Also good: calls reflected C++ method directly
tc:translate(Vec3(1, 0, 0) * dt)
```

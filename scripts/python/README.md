# Python 3 Sample Game — Cyber Grid

A complete, modular 3D lane-dodging crystal-collector sample game written in **Python 3** and executed by Tessel's `pybind11` backend + `TypeRegistry` v2 automatic reflection proxy (`PyComponentProxy`).

## Script Layout

| File | Attached Entity | Role |
| :--- | :--- | :--- |
| `game_controller.py` | `PyGameController` | Builds the neon grid arena, central pylon, glowing player drone, 4 sweeping patrol drones, and respawning data crystals. Tracks score, waves, lives, invulnerability, and particle bursts. |
| `player_controller.py` | `PyPlayer` | Reads `tessel.input` (`WASD`/Arrows + `Space` phase dash), updates `TransformComponent.Position` and `PointLightComponent` via Python attribute syntax. |
| `patrol_drone.py` | `PyDrone_0..3` | Sweeps horizontally across assigned Z lanes, rotates using reflected `tc.rotate_euler(tessel.Vec3(...))`, and pulses its light radius. |

## Try Live Hot-Reload (`F10`)

1. Run `./build/Tessel --sample python`.
2. Edit `patrol_drone.py` (e.g., speed multiplier or light pulse amplitude).
3. Press **`F10`** (or **Engine → Reload Scripts**) — Tessel executes the updated `.py` source inside a brand-new namespace dictionary without stale `sys.modules` caching!

## Introspection Bonus

Open the **`Script Console`** panel in the `F1` editor, pick **Python**, and try:

```python
dir(tessel.world.find_by_name("PyPlayer").get_component("TransformComponent"))
```

Because `PyComponentProxy` implements `__dir__`, Python reports every reflected field and method live from `TypeRegistry` v2!

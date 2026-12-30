# Lesson 13 — Sample Games & Full Engine Validation

- **Branch**: `tutorial-13-sample-games` (merged into `main`)
- **Previous**: [Lesson 12 — Dear ImGui Editor Overlay](12-imgui-editor.md)

## Learning Objectives
1. Wrap the engine in a reusable `ISampleGame` interface and `SampleHost` (`include/tessel/samples/`).
2. Build **3 self-contained procedural 3D sample games** exercising every engine subsystem:
   - **Gravity Arena (`arena`)**: Central vortex radial gravity, 8 shadow-casting stone pillars, orbiting/chasing hazards, collectible orbs, `EventBus` scoring, additive particle bursts.
   - **3D Deferred Breakout (`breakout`)**: Specular walls, 4×8 bricks (2-HP top row with clean penetration separation & row gap > ball diameter), dynamic ECS destruction/respawn, moving point-light energy ball.
   - **3D Raycast Gallery (`gallery`)**: Timed shooting gallery with rotated `OBB` ray picking (`Ray::from_screen` + `Ray::intersect_obb`), collider sync before hit-testing, and transient impact flash point lights submitted in `on_draw(dt)`.
3. Validate the entire engine with a **29-test asset-free CTest suite** plus an **OpenGL 4.1 Core `--headless-smoke` test** across all 3 samples.

## Key Lessons Learned from Engine Testing
- Always sync collision volumes (`BoxColliderComponent::on_update(0)`) **after** animating transforms and **before** ray-picking.
- Submit transient lights inside `on_draw(dt)` (after `renderer_.begin_frame()`), never inside `on_update(dt)` where they get cleared.
- Size Breakout brick row gaps (`0.75`) larger than the ball diameter (`0.70`) so bouncing balls never pinball between adjacent rows.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel --headless-smoke
./build/Tessel
```

## Exercises
1. Create a 4th sample implementing `ISampleGame` (e.g., a 3D physics pinball table or voxel explorer) and register it in `SampleHost::init()`.
2. Add high-score persistence using `tinyxml2` or JSON.

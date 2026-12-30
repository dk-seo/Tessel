# Lesson 12 — Dear ImGui Editor Overlay & Live Inspector

- **Branch**: `tutorial-12-imgui-editor`
- **Previous**: [Lesson 11 — SSAO, Bilateral Blur, & Particles](11-ssao-particles.md)
- **Next**: [Lesson 13 — Sample Games & Full Engine Validation](13-sample-games.md)

## Learning Objectives
1. Integrate **Dear ImGui v1.91.5** using its built-in OpenGL 3 loader (`#version 410`) and GLFW backend (`editor_ui.hpp/.cpp`).
2. Drive a live **Component Inspector** directly from `TypeRegistry` reflection — zero boilerplate per component!
3. Expose live **Deferred Renderer controls** (debug view selector, SSAO/ESM toggles, clamped ESM exponent `[5, 80]`, ambient/sun color, `F9` shader hot-reload) and per-pass **`Profiler` timings**.
4. Properly gate input capture (`wants_mouse_capture()` / `wants_keyboard_capture()`) even when editor panels are hidden so the always-on HUD never clicks through into the 3D scene.

## Key Pattern: Reflection-Driven Inspector
```cpp
const TypeInfo* info = TypeRegistry::instance().find_type(comp->type_name());
for (const auto& field : info->fields) {
    FieldValue val = field.getter(comp.get());
    // Render Checkbox / DragInt / DragFloat / InputText / DragFloat3 / ColorEdit4
    // Call field.setter(...) when edited!
}
```
Any component registered with `TypeRegistry` automatically becomes editable at runtime.

## Build & Verify
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/Tessel --headless-smoke
```

## Exercises
1. Add an **"Add Entity"** button in the Scene Hierarchy panel that spawns a cube at the origin.
2. Add a **"Save Scene XML"** menu item calling `xml_loader::save_scene_xml()`.

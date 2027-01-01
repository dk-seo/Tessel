# Lesson 05 — Reflection, XML Serialization, & Game State Machine

- **Branch**: `tutorial-05-reflection-serialization-state`
- **Previous**: [Lesson 04 — Components, ECS Queries, & Prefabs](04-components-and-ecs.md)
- **Next**: [Lesson 06 — 3D Collision, Ray Picking, & Audio](06-collision-and-audio.md)
- **Prerequisites**: Lesson 04, `std::variant`, pointer-to-member syntax (`MemberT ObjT::*`), `if constexpr`, basic XML structure.

## Learning Objectives
1. Build lightweight **runtime reflection** (`TypeRegistry`, `TypeInfo`, `FieldInfo`) using `std::variant` and `if constexpr` so editors and serializers share a single schema.
2. Serialize and deserialize multi-root scene XML documents using **`tinyxml2`** (`xml_loader.hpp/.cpp`).
3. Manage game flow (Title → Playing → Pause Overlay → Game Over) cleanly with a **deferred-transition `StateStack`**.

---

## 1. Three Pillars of Data-Driven Engines

Hard-coding every level, enemy stat, and inspector slider in C++ does not scale. Lesson 05 adds the three systems that make Tessel **data-driven**:

```text
  TypeRegistry (Reflection)       tinyxml2 (XML Scene I/O)       StateStack (Game Flow)
  +-------------------------+     +-----------------------+      +--------------------+
  | "TransformComponent"    |     | <Object>              |      | [PauseOverlay] top |
  |   - Position : Vec3     |     |   <Hash Name="Hero"/> |      | [PlayingState]     |
  |   - Scale    : Vec3     |     |   <ScriptComponent>   |      | [TitleState]   bot |
  |   - Rotation : Vec3     |     | </Object>             |      +--------------------+
  +------------+------------+     +-----------------------+
               |
               +---> Drives Lesson 12's Dear ImGui Inspector automatically!
```

`CMakeLists.txt` adds `tinyxml2` (`10.0.0`) via `FetchContent` (with `tinyxml2_BUILD_TESTING OFF` to keep builds fast).

---

## 2. Step-by-Step Implementation

### Step 2.1: Runtime Reflection (`include/tessel/core/reflection.hpp` & `src/core/reflection.cpp`)

C++20 does not yet have built-in static reflection, so engines build a tiny opt-in registry. Tessel models every reflected value with a closed `std::variant`:

```cpp
enum class FieldType { Bool, Int, Float, String, Vec2, Vec3, Vec4 };
using FieldValue = std::variant<bool, i32, f32, std::string, Vec2, Vec3, Vec4>;

struct FieldInfo {
    std::string name;
    FieldType type = FieldType::Float;
    std::function<FieldValue(const void*)> getter;
    std::function<void(void*, const FieldValue&)> setter;
};
```

The magic that keeps registration down to **one line per field** is `TypeRegistry::make_field()`, combining C++ **pointer-to-member** syntax with `if constexpr`:

```cpp
template <typename T>
inline FieldType deduce_field_type() {
    if constexpr (std::is_same_v<T, bool>) return FieldType::Bool;
    else if constexpr (std::is_same_v<T, i32>) return FieldType::Int;
    else if constexpr (std::is_same_v<T, f32>) return FieldType::Float;
    else if constexpr (std::is_same_v<T, std::string>) return FieldType::String;
    else if constexpr (std::is_same_v<T, Vec2>) return FieldType::Vec2;
    else if constexpr (std::is_same_v<T, Vec3>) return FieldType::Vec3;
    else if constexpr (std::is_same_v<T, Vec4>) return FieldType::Vec4;
    else static_assert(!sizeof(T), "Unsupported reflected field type");
}

template <typename ObjT, typename MemberT>
FieldInfo TypeRegistry::make_field(const std::string& name, MemberT ObjT::* member) {
    FieldInfo info;
    info.name = name;
    info.type = deduce_field_type<MemberT>();
    info.getter = [member](const void* obj) -> FieldValue {
        return static_cast<const ObjT*>(obj)->*member;
    };
    info.setter = [member](void* obj, const FieldValue& val) {
        if (const auto* typed = std::get_if<MemberT>(&val)) {
            static_cast<ObjT*>(obj)->*member = *typed;
        }
    };
    return info;
}
```

Look how clean registering a component becomes later in Lesson 08:

```cpp
auto& t = reg.register_type("TransformComponent");
t.fields.push_back(TypeRegistry::make_field("Position", &TransformComponent::position));
t.fields.push_back(TypeRegistry::make_field("Scale",    &TransformComponent::scale));
t.fields.push_back(TypeRegistry::make_field("Rotation", &TransformComponent::rotation));
```

- Notice `static_assert(!sizeof(T), ...)` in the `else` branch — writing `static_assert(false, ...)` used to fail eagerly before C++23, whereas `!sizeof(T)` depends on `T` so it only fires if an unsupported type is actually instantiated!
- Notice `std::get_if<MemberT>(&val)` in `setter`: passing a mismatched variant type silently ignores the write instead of throwing `std::bad_variant_access`.

### Step 2.2: XML Scene Serialization (`include/tessel/core/xml_loader.hpp` & `src/core/xml_loader.cpp`)

`xml_loader` translates between disk XML files and plain C++ DTOs (`SceneData` → `EntityData` → `ComponentData`), completely decoupled from OpenGL or `World`:

```cpp
using XmlParamValue = std::variant<bool, i32, f32, std::string, Vec3>;
```

Key design details inside `src/core/xml_loader.cpp`:

1. **Multi-root `<Object>` support:** `load_scene_xml()` iterates every sibling `<Object>` at the document root, reading `<Hash Type="..."/>`, `<Hash Name="..."/>`, and `<ObjectComponentVector>/<ScriptComponent>`.
2. **`TransformComponent` positional `<Vector3f>` convention:** Because `TransformComponent` writes 3 unnamed `<Vector3f>` elements in fixed order, `parse_component_params` and `save_scene_xml` map indices `0, 1, 2` to `mPosition`, `mScale` (defaulting to `{1,1,1}`), and `mRotation`.
3. **Named `<Vector3f Name="...">` preservation for other components:** Non-transform components serialize `Name="<key>"` on `<Vector3f>` elements so multiple vector fields (e.g., `offset` and `velocity`) round-trip without overwriting each other!
4. **Safe numeric conversion in `ComponentData::get_int()`:** Converting an arbitrary `f32` (`NaN`, `Inf`, or `1e20f`) directly to `i32` is **undefined behavior** in C++. So `get_int()` validates before casting:
   ```cpp
   if (const auto* fv = std::get_if<f32>(&it->second)) {
       if (std::isfinite(*fv) &&
           *fv >= static_cast<f32>(std::numeric_limits<i32>::min()) &&
           *fv <= static_cast<f32>(std::numeric_limits<i32>::max())) {
           return static_cast<i32>(*fv);
       }
   }
   ```
5. **Asset references:** `<Mesh>`, `<Material>`, and `<Sprite>` wrapper tags normalize to keys `"mMesh"`, `"mMaterial"`, and `"mSprite"` on both load and save.
6. **Material XML loader:** `xml_loader::load_materials(filepath)` feeds directly into `MaterialLibrary` in Lesson 08.

### Step 2.3: Deferred-Transition `StateStack` (`include/tessel/core/state_machine.hpp` & `src/core/state_machine.cpp`)

Games naturally behave like a **stack** of modes:

```text
Push(Title)     ->  [ Title ]
Push(Playing)   ->  Title::on_pause()   ->  [ Title, Playing ]
Push(Pause)     ->  Playing::on_pause() ->  [ Title, Playing, Pause ]
Pop()           ->  Pause::on_exit()    ->  Playing::on_resume()
Replace(Over)   ->  Playing::on_exit()  ->  Over::on_enter()  (Title NOT resumed!)
```

#### Why Deferred Transitions?
If `PlayingState::on_update(dt)` called `stack.pop()` *directly* while `StateStack::update()` was iterating `stack_`, it would destroy the active `PlayingState` mid-function and invalidate the loop index!

Instead, `push()`, `pop()`, `replace()`, and `clear()` append a `PendingAction` to `pending_`. At safe boundaries (both before and after `on_update()`), `apply_pending()` drains the queue:

```cpp
void StateStack::apply_pending() {
    while (!pending_.empty()) {
        std::vector<PendingAction> batch;
        batch.swap(pending_);

        for (auto& action : batch) {
            switch (action.type) {
                case ActionType::Push:
                    if (!stack_.empty()) stack_.back()->on_pause();
                    stack_.push_back(std::move(action.state));
                    stack_.back()->on_enter();
                    break;
                case ActionType::Pop:
                    if (!stack_.empty()) {
                        stack_.back()->on_exit();
                        stack_.pop_back();
                    }
                    if (!stack_.empty()) stack_.back()->on_resume();
                    break;
                case ActionType::Replace:
                    if (!stack_.empty()) {
                        stack_.back()->on_exit();
                        stack_.pop_back();
                    }
                    // Replace intentionally skips on_resume() on the underlying state.
                    stack_.push_back(std::move(action.state));
                    stack_.back()->on_enter();
                    break;
                case ActionType::Clear:
                    while (!stack_.empty()) {
                        stack_.back()->on_exit();
                        stack_.pop_back();
                    }
                    break;
            }
        }
    }
}
```

Look closely at the **subtle `while (!pending_.empty())` + `batch.swap(pending_)` pattern**:
If a state's `on_enter()` calls `stack.push<IntroCutscene>()` (a chained self-transition!), it pushes into the now-empty `pending_` vector **without** invalidating the `batch` range-for loop, and the outer `while` loop drains it cleanly right after.

#### Transparency for Overlays
- **`update(dt)` walks top-to-bottom** and stops at the first state where `transparent_update() == false`. A pause menu returns `false` so gameplay freezes underneath it.
- **`draw(dt)` walks downward to find the lowest state** needed (stopping at the first opaque state where `transparent_draw() == false`), then renders **bottom-to-top** so a semi-transparent pause overlay draws cleanly *on top of* the frozen game scene!

And in `~StateStack()`:

```cpp
StateStack::~StateStack() {
    pending_.clear();
    while (!stack_.empty()) {
        auto state = std::move(stack_.back());
        stack_.pop_back();
        state->on_exit();
    }
    pending_.clear();
}
```

Discarding `pending_` and popping each state directly guarantees deterministic top-to-bottom `on_exit()` cleanup with zero spurious new pushes during destruction.

---

## 3. Pitfalls & Edge Cases Avoided

- **Eager `static_assert(false)` in `deduce_field_type`:** Using `!sizeof(T)` makes the assertion type-dependent for C++20 portability.
- **Undefined `f32 -> i32` conversion in `get_int()`:** Guarded with `std::isfinite` and `std::numeric_limits<i32>` range checks.
- **Lost keys on non-Transform `<Vector3f>` tags:** `save_scene_xml` writes `Name="..."` and `parse_component_params` reads it back.
- **Spurious `on_resume()` on `Replace`:** Replacing an overlay with a new screen intentionally skips `on_resume()` on the state buried underneath.
- **Iterator invalidation on chained state transitions:** `batch.swap(pending_)` inside `while (!pending_.empty())` handles transitions triggered from `on_enter()` / `on_exit()`.
- **`replace(nullptr)` handling:** Safely degrades to `pop()` rather than pushing a null state.

---

## 4. Putting It Together (`src/main.cpp` & Verification)

Lesson 05's `src/main.cpp` pushes `TitleState` and a transparent `PauseOverlay` onto a `StateStack`, calls `apply_pending()`, and invokes `draw(1/60)`. Console output shows `Title` pausing, `PauseOverlay` entering and drawing over `Title`, and both cleanly exiting on destruction.

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- `reflection` — Verifies `TypeRegistry::make_field()` registers and reads/writes typed fields while ignoring mismatched `FieldValue` alternatives.
- `xml_roundtrip` — Writes a scene to `std::filesystem::temp_directory_path()`, reloads it via `load_scene_xml()`, and verifies entity metadata, component counts, `TransformComponent` vectors, and non-Transform named `<Vector3f>` keys round-trip accurately.
- `state_stack_lifecycle_and_transparency` — Verifies `Push`/`Pop`/`Replace` callbacks, top-down `transparent_update()`, and bottom-up `transparent_draw()`.
- `state_stack_deferred_self_transition` — Verifies a state calling `replace()`/`pop()` inside `on_update()` or chaining transitions in `on_enter()` executes cleanly without crashes.

---

## 5. Hands-On Exercises

1. **Reflection-driven XML serializer:** Write `serialize_entity(const Entity&)` that loops over `TypeRegistry::instance().find_type(comp->type_name())->fields` instead of hard-coding field names.
2. **Fade transition state:** Create a `FadeState` returning `transparent_draw() == true` that counts down `0.5s`, calls `stack.replace(next_state)` halfway through, and draws a fade quad.
3. **Add `Vec2` and `Vec4` XML support:** Extend `XmlParamValue` and `xml_loader.cpp` to round-trip `Vec2` and `Vec4` (matching `FieldValue` in `reflection.hpp`).

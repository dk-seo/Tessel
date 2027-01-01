# Lesson 14 — Advanced Reflection, Factories, & Reflection-Driven Serialization

- **Branch**: `tutorial-14-advanced-reflection`
- **Previous**: [Lesson 13 — Sample Games, Engine Integration, & Full Validation](13-sample-games.md)
- **Next**: [Lesson 15 — Script Runtime & Lua 5.4 Scripting](15-lua-scripting.md)
- **Prerequisites**: Lesson 05 (`TypeRegistry` & XML), Lesson 12 (`EditorUI` Inspector), C++20 `std::index_sequence` & `std::span`.

## Learning Objectives
1. Expand `TypeRegistry` from a 7-type field table into a full **runtime reflection system** supporting **methods, enums, properties, attributes, and `std::type_index` lookups**.
2. Type-erase arbitrary C++ member functions safely using **`std::index_sequence`** and benign numeric widening (`i32` ↔ `f32` ↔ `f64`).
3. Decouple dynamic component creation from rendering dependencies using a lightweight **`ComponentContext` service bag** and **`ComponentFactory`**.
4. Drive **XML world serialization** (`serialize_world` / `deserialize_world`) and **Editor Inspector** widgets (HDR colors, ranges, tooltips, enums, **Add/Remove Component**) straight from `TypeRegistry`.

---

## 1. Why Upgrade Reflection Before Adding Scripting?

Lesson 05's minimal `TypeRegistry` could only read and write 7 field types. That worked for a simple Inspector, but **two** things break as soon as you want dynamic scenes or scripting languages (Lua in Lesson 15, Python in Lesson 16):

1. **Per-component binding explosion:** Without reflected **methods** and **component factories**, adding a new C++ component forces you to write glue code in *three* places: XML loader, Dear ImGui Inspector, and *every* scripting backend!
2. **Missing metadata:** Without `FieldAttributes` (`read_only`, `ColorHDR`, `has_range`, `enum_type`), the Inspector had to guess that *every* `Vec4` is an HDR light color, and scripts couldn't be stopped from mutating read-only properties like `Entity::id`.

```text
                       +------------------------------+
                       |       TypeRegistry v2        |
                       |  Fields + Attributes         |
                       |  Properties (get/set funcs)  |
                       |  Enums (name <-> int value)  |
                       |  Methods (type-erased call)  |
                       |  ComponentFactory + Context  |
                       +---+-----------+----------+---+
                           |           |          |
            +--------------+           |          +---------------+
            v                          v                          v
  +--------------------+    +--------------------+    +----------------------+
  |   xml_loader.cpp   |    |    editor_ui.cpp   |    | Lua 5.4 / Python 3   |
  | serialize_world()  |    | Widgets + Add/Rem  |    | Auto __index/getattr |
  +--------------------+    +--------------------+    +----------------------+
```

Register a component **once** in C++, and serialization, UI, Lua, and Python all gain it automatically!

---

## 2. Step-by-Step Implementation

### Step 2.1: Expanded Types, Hints, & Enums (`include/tessel/core/reflection.hpp`)

We introduce a strongly typed `EntityId` wrapper (so serializers and editors distinguish entity references from plain integers) and widen `FieldValue` to 14 runtime alternatives plus `std::monostate` for `void` method returns:

```cpp
enum class FieldType {
    Void, Bool, Int, UInt, Float, Double, String,
    Vec2, Vec3, Vec4, Quat, Mat4, StringId, EntityId, Enum
};

using FieldValue = std::variant<
    std::monostate, bool, i32, u32, f32, f64, std::string,
    Vec2, Vec3, Vec4, Quat, Mat4, StringId, EntityId>;
```

Every `FieldInfo` now carries `FieldAttributes`:

```cpp
enum class FieldHint { Default, ColorRGB, ColorHDR, AngleDegrees, AssetPath, EntityRef };

struct FieldAttributes {
    FieldHint hint = FieldHint::Default;
    bool read_only = false;
    bool serializable = true;
    bool has_range = false;
    f32 min_val = 0.0f;
    f32 max_val = 0.0f;
    f32 step = 0.1f;
    std::string enum_type;
    std::string tooltip;
};
```

And enums are registered once with bidirectional string ↔ integer lookup via `EnumInfo`:

```cpp
reg.register_enum("ScriptLanguage", {
    {"Lua",    0},
    {"Python", 1}
});
```

### Step 2.2: Type-Erased Member Methods With `std::index_sequence`

Scripts pass arguments as dynamic lists (`std::span<const FieldValue>`). `TypeRegistry::make_method()` turns **any** C++ member function (const or non-const, `void` or value-returning) into a uniform `MethodInfo::invoker`:

```cpp
template <typename ObjT, typename RetT, typename... Args, std::size_t... Is>
inline FieldValue invoke_member_impl(ObjT* obj,
                                     RetT (ObjT::*fn)(Args...),
                                     std::span<const FieldValue> args,
                                     const std::string& method_name,
                                     std::index_sequence<Is...>) {
    if (args.size() != sizeof...(Args)) {
        throw std::invalid_argument("Method '" + method_name + "' expected " +
                                    std::to_string(sizeof...(Args)) + " argument(s)");
    }
    std::tuple<std::decay_t<Args>...> unpacked{
        extract_arg_or_throw<Args>(args, Is, method_name)...
    };
    if constexpr (std::is_void_v<RetT>) {
        (obj->*fn)(std::get<Is>(unpacked)...);
        return std::monostate{};
    } else {
        return box_return_value((obj->*fn)(std::get<Is>(unpacked)...));
    }
}
```

Why **`try_extract_field_value<T>()`** matters for scripting:
- Lua and Python don't distinguish `i32` from `f32` vs `f64` the way C++ does. When a script calls `tc:translate(Vec3(...))` or `obj:add_speed(3)` (passing an integer where C++ expects `f32`), `try_extract_field_value` performs **safe numeric widening** (checking `std::isfinite` and integer bounds) instead of failing needlessly.
- Calling `TypeInfo::invoke_method()` catches any `std::invalid_argument` and returns `std::nullopt` with a clear error message in `err_out`.

### Step 2.3: `ComponentContext` & Factories (Avoiding Circular Dependencies)

Components like `MeshRendererComponent` require `(DeferredRenderer*, AssetManager*)` in their constructor, while `tessel_core` **cannot** depend on `tessel_render`!

`ComponentContext` solves this cleanly with a tiny type-erased service bag:

```cpp
class ComponentContext {
public:
    template <typename T> void set(T* service) { services_[typeid(T)] = service; }
    template <typename T> T* get() const { /* lookup & static_cast<T*> */ }
private:
    std::unordered_map<std::type_index, void*> services_;
};
```

In `SampleHost::init()`, we register the live host subsystems once:

```cpp
comp_ctx_.set(&renderer_);
comp_ctx_.set(&assets_);
comp_ctx_.set(&world_);
```

And in `src/engine/components.cpp`, `register_engine_components()` binds factories right alongside fields and methods:

```cpp
t.factory = TypeRegistry::make_component_factory<MeshRendererComponent>(
    [](Entity& e, const ComponentContext& ctx) -> Component* {
        return e.add_component<MeshRendererComponent>(
            ctx.get<DeferredRenderer>(), ctx.get<AssetManager>());
    });
```

Default-constructible components (`TransformComponent`, `BoxColliderComponent`) simply call `TypeRegistry::make_default_component_factory<T>()`.

### Step 2.4: Computed Properties (`make_property`)

Not every reflected value maps directly to a raw public field. `Entity` stores private `name_`, `tag_`, `active_`, and `id_`, and `BoxColliderComponent` stores nested `local_aabb.min` / `local_aabb.max`. `TypeRegistry::make_property()` wraps getter/setter lambdas so they behave identically to normal fields — omitting the setter automatically sets `attrs.read_only = true`!

### Step 2.5: Reflection-Driven XML World Serialization (`xml_loader.cpp`)

`XmlParamValue` now supports `Vector2f`, `Vector4f`, `UInt32`, and `Float64` in addition to the existing types. Two new functions replace hand-coded per-component XML serializers:

- **`xml_loader::serialize_world(const World&)`** walks every entity and component, looks up its `TypeInfo`, skips fields with `serializable == false`, converts `Enum` values to **human-readable string names** via `EnumInfo::name_of()`, and produces a `SceneData` DTO.
- **`xml_loader::deserialize_world(const SceneData&, World&, const ComponentContext&)`** creates each entity, instantiates components via `TypeInfo::factory.add_to_entity()`, and applies every parameter through `field->setter` (parsing enum strings back to `i32` via `EnumInfo::value_of()`).

Legacy scene XML files using `TransformComponent`'s `mPosition` / `mScale` / `mRotation` keys remain 100% compatible!

### Step 2.6: Attribute-Driven Editor Inspector (`src/editor/editor_ui.cpp`)

`EditorUI::draw_inspector()` now honors every new metadata feature:
- **`read_only`** wraps controls in `ImGui::BeginDisabled()` / `EndDisabled()`.
- **`has_range`** switches `DragFloat`/`DragInt` to bounded `SliderFloat`/`SliderInt`.
- **`FieldHint::ColorHDR`** shows `ColorEdit3` + HDR intensity drag (`[0, 100]`), **`ColorRGB`** shows `ColorEdit3`, and plain `Vec4` shows `DragFloat4`.
- **`FieldType::Enum`** populates an `ImGui::Combo` directly from `EnumInfo::entries`.
- **Component lifecycle controls:** Each component header gets a **Remove Component** button (deferred until after the loop so iterators stay valid), and the bottom of the panel gets a **+ Add Component** combo listing every registered component type not yet attached to the entity.

---

## 3. Pitfalls & Edge Cases Avoided

- **Iterating components while removing one in ImGui:** Calling `remove_from_entity()` inside the `for (const auto& comp : entity->components())` loop invalidates references. We store `pending_remove_type` and remove strictly *after* the loop finishes.
- **Hard-coded `Vec4` as HDR color:** Moving HDR behavior to `FieldHint::ColorHDR` lets non-color `Vec4` fields edit normally as 4-component vectors.
- **Enum integer drift in saved XML files:** Storing enum *names* (`"Patrol"`, `"Python"`) instead of raw ints keeps scene XML files readable and resilient when enum entries are reordered.
- **Read-only enforcement in runtime writes:** Both `make_field()` and `make_property()` check `info.attrs.read_only` inside the setter lambda itself, so even direct C++ or script writes cannot mutate read-only properties.
- **Negative values cast to `u32`:** `try_extract_field_value<u32>()` explicitly rejects negative `i32`, `NaN`, and out-of-range floats.

---

## 4. Verification

### Build & Run Tests
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_UPDATES_DISCONNECTED=ON
cmake --build build -j
ctest --test-dir build --output-on-failure -V
```

### New Automated Tests (`tests/core/reflection.cpp`, `tests/core/xml_loader.cpp`, `tests/engine/components.cpp`)
- `core.reflection` — `MethodsAndEnumsInvocationAndWidening`, `NullObjectSafetyForFieldsEnumsPropertiesAndMethods`, `NumericOverflowNaNInfAndBoundaryExtraction`, `ReadOnlyFieldsAndSetterlessPropertiesRejectWrites`, `MethodArityTypeMismatchAndThrownExceptions`, `EmptyAndSignedEnums`.
- `core.xml` — `ReflectedWorldXmlRoundtrip`, `MissingMalformedAndEmptyXmlSafety`, `XmlInt32AndUInt32OverflowAndNegativeRejection`, `ComponentDataNaNInfAndDoubleConversions`, `TransformMixedLegacyAndReflectedKeysRoundtrip`, `DeserializeUnknownComponentsAndDirtyParamsResilience`, `HundredEntitySpecialCharStressRoundtrip`, `EnumFieldXmlSerializationRoundtripAndInvalidNameSafety`.
- `engine.components` — `ComponentFactoriesAddInvokeAndRemove`, `NullServiceFactoriesAndZeroScaleForwardFallback`, `EntityReflectedPropertiesReadWriteAndReadOnlyId`.

---

## 5. Hands-On Exercises

1. **Method Invoke Panel in Inspector:** Add a `"Methods"` collapsible section inside `draw_inspector()` that lists zero-arg reflected methods (like `forward()` or `sync_obb()`) as clickable buttons!
2. **Duplicate Entity button:** Implement `"Duplicate"` in `Scene Hierarchy` by serializing the selected entity via `TypeRegistry` fields and instantiating a copy via `ComponentFactory`.
3. **Reflect `Quat` XML serialization:** Extend `XmlParamValue`, `field_value_to_xml`, and `xml_to_field_value` in `src/core/xml_loader.cpp` to round-trip `Quat` values.

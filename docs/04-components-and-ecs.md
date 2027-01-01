# Lesson 04 — Component Architecture, ECS Queries, & Prefabs

- **Branch**: `tutorial-04-components-and-ecs`
- **Previous**: [Lesson 03 — EventBus, JobSystem, Profiler, & SystemManager](03-events-jobs-systems.md)
- **Next**: [Lesson 05 — Reflection, XML Serialization, & Game State Machine](05-reflection-serialization-state.md)
- **Prerequisites**: Lesson 03, polymorphism, `std::unique_ptr`, `std::type_index`, variadic templates & fold expressions.

## Learning Objectives
1. Replace rigid inheritance hierarchies with **component-based composition** (`Component`, `Entity`, `World`).
2. Design **dual-indexed component storage** combining deterministic lifecycle order with O(1) typed lookups.
3. Guard against **reentrant mutation** (`add_component` replacement, `remove_component`, `create_entity`, `destroy_entity`) while iterating mid-frame.
4. Write variadic, index-safe **`World::each<CompTs...>()`** queries using C++ fold expressions.
5. Stamp out reusable entity archetypes with **`PrefabRegistry`**.

---

## 1. Why Composition Beats Deep Inheritance

Imagine designing a game with classic OOP inheritance:

```text
GameObject
├── RenderableObject
│   ├── StaticMesh
│   └── PhysicsMesh
│       └── MovingEnemy
└── LightObject
    └── GlowingBullet  <-- wait: it needs Mesh + Physics + Light!
```

Every time a new combination appears (a *moving, glowing, destructible pickup* or a *static, invisible trigger collider*), you either duplicate code or stumble into the **diamond inheritance problem**.

Component composition flips the question from *"What IS this object?"* to *"What DOES this object have?"*:

```text
World
├── Entity "PlayerCore"
│   ├── TransformComponent
│   ├── MeshRendererComponent
│   ├── BoxColliderComponent
│   └── PointLightComponent
└── Entity "Pillar_0"
    ├── TransformComponent
    ├── MeshRendererComponent
    └── BoxColliderComponent
```

Every `Entity` is a lightweight container (`id_`, `name_`, `tag_`, `active_`) holding independent `Component` instances. Later lessons attach `TransformComponent`, `MeshRendererComponent`, `BoxColliderComponent`, and `PointLightComponent` without touching `ecs.hpp` at all!

---

## 2. Architecture: Dual Component Storage in `Entity`

An `Entity` needs two different access patterns:
1. **Ordered iteration** for `init_components()`, `update_components(dt)`, `draw_components(dt)`, and **reverse-order** `shutdown_components()` (so dependent components shut down *before* the `TransformComponent` they reference).
2. **Fast typed lookup** (`entity->get_component<TransformComponent>()`) called thousands of times per frame.

Tessel pairs two containers inside `Entity` (`include/tessel/core/ecs.hpp`):

```text
Entity
├── components_:       vector<unique_ptr<Component>>      (owns lifetime & order)
├── typed_map_:        unordered_map<type_index, Component*> (O(1) typed lookup)
├── deferred_garbage_: vector<unique_ptr<Component>>      (safe reentrant teardown)
├── dispatch_depth_:   u32                                (active callback nesting)
└── needs_compact_:    bool                               (erased slots to clean up)
```

- `components_` is the **single owner** via `std::unique_ptr<Component>`.
- `typed_map_` stores non-owning raw pointers keyed by `std::type_index(typeid(T))` — updated on every add, replacement, removal, and shutdown.
- `get_component_by_name(type_name)` walks `components_` linearly for string-driven tooling (such as reflection and XML scene loading in Lesson 05).

---

## 3. Step-by-Step Implementation

### Step 3.1: `Component` Lifecycle

```cpp
class Component {
public:
    virtual ~Component() = default;
    virtual std::string type_name() const = 0;

    virtual void on_init() {}
    virtual void on_update(f32 /*dt*/) {}
    virtual void on_draw(f32 /*dt*/) {}
    virtual void on_shutdown() {}

    Entity* owner() const { return owner_; }
    bool enabled() const { return enabled_; }
    void set_enabled(bool e) { enabled_ = e; }

private:
    Entity* owner_ = nullptr;
    bool enabled_ = true;
    friend class Entity;
};
```

Because `owner_` is set inside `Entity::add_component<T>()` (and `Entity` is a `friend`), components can reliably query sibling components via `owner()->get_component<TransformComponent>()` in `on_init()`, `on_update()`, and `on_draw()`.

### Step 3.2: Safe Reentrant `add_component<T>()` and `remove_component<T>()`

Think about what happens when a component calls `owner()->remove_component<Self>()` or replaces a sibling via `owner()->add_component<Other>()` **from inside `on_update()`**:

1. If `remove_component()` immediately called `components_.erase(cit)`, it would shift later elements left (skipping the next component in the loop!) and destroy `this` while `on_update()` is still executing on its stack frame (**instant use-after-free**!).
2. If `add_component()` destroyed the old component while an outer `init_components()`/`update_components()`/`draw_components()` loop is active, any caller holding a pointer to that component during dispatch could crash.

Tessel solves this cleanly with `dispatch_depth_`, `needs_compact_`, and `deferred_garbage_`:

```cpp
struct Guard {
    Entity* self;
    explicit Guard(Entity* s) : self(s) { ++self->dispatch_depth_; }
    ~Guard() {
        if (--self->dispatch_depth_ == 0) {
            self->compact_components();
        }
    }
} guard(this);
```

When `remove_component<T>()` runs while `dispatch_depth_ > 0`:
1. Removes `tid` from `typed_map_` immediately (so `has_component<T>()` is already `false`).
2. Moves ownership out of `*cit` (leaving a `nullptr` tombstone — **no vector shift!**) and sets `needs_compact_ = true`.
3. Calls `old_comp->on_shutdown()`.
4. Parks `old_comp` in `deferred_garbage_` so its memory remains alive until the outermost `Guard` finishes and calls `compact_components()`.

When `dispatch_depth_ == 0`, `components_.erase(cit)` runs immediately and `old_comp` is destroyed right after `on_shutdown()`.

Similarly, `add_component<T>()` checks `typed_map_` for an existing component of type `T`, swaps the new `unique_ptr` directly into the existing slot, invokes `old_comp->on_shutdown()`, and defers freeing `old_comp` if `dispatch_depth_ > 0`.

### Step 3.3: Detached Reverse-Order Shutdown

```cpp
void Entity::shutdown_components() {
    auto local = std::move(components_);
    components_.clear();
    typed_map_.clear();
    needs_compact_ = false;
    deferred_garbage_.clear();
    for (auto it = local.rbegin(); it != local.rend(); ++it) {
        if (*it) {
            (*it)->on_shutdown();
        }
    }
}
```

Moving `components_` into `local` and clearing `typed_map_` **before** calling any `on_shutdown()` ensures reentrant lookups during shutdown see a clean detached entity and never double-shutdown a component.

### Step 3.4: Index-Safe `World` Loops & Variadic Queries

If an enemy's `on_update()` spawns a bullet via `world.create_entity("Bullet")`, `entities_.push_back(...)` may reallocate the vector buffer — immediately **invalidating range-for iterators**!

Instead, `World::init_all()`, `update_all()`, `draw_all()`, and `each<CompTs...>()` snapshot `count = entities_.size()` and index by integer:

```cpp
template <typename... CompTs, typename Fn>
void each(Fn&& fn) {
    const std::size_t count = entities_.size();
    for (std::size_t i = 0; i < count && i < entities_.size(); ++i) {
        Entity* e = entities_[i].get();
        if (!e->active()) {
            continue;
        }
        if ((e->has_component<CompTs>() && ...)) {
            fn(*e, *e->get_component<CompTs>()...);
        }
    }
}
```

Look at two neat C++20 features working together:
- **Fold expression `(e->has_component<CompTs>() && ...)`** tests every requested component type in zero-overhead inline code.
- **Pack expansion `*e->get_component<CompTs>()...`** unpacks matching references straight into your lambda: `world.each<PosComp, VelComp>([](Entity& e, PosComp& p, VelComp& v) { ... });`.
- Entities newly spawned mid-iteration have indices `>= count`, so they are cleanly picked up on the **next** frame instead of running half-initialized.

### Step 3.5: Deferred Entity Destruction (`flush_destroyed()` & `clear()`)

Calling `world.destroy_entity(id)` never frees memory immediately — it only appends `id` to `pending_destroy_`. After `update_all()` finishes walking all entities, `flush_destroyed()` runs:

```cpp
void World::flush_destroyed() {
    if (pending_destroy_.empty()) {
        return;
    }
    std::vector<u32> batch;
    batch.swap(pending_destroy_);
    for (u32 id : batch) {
        auto it = std::find_if(entities_.begin(), entities_.end(),
                               [id](const std::unique_ptr<Entity>& e) { return e->id() == id; });
        if (it != entities_.end()) {
            std::unique_ptr<Entity> owned = std::move(*it);
            entities_.erase(it);
            owned->shutdown_components();
        }
    }
}
```

Swapping `pending_destroy_` into `batch` and erasing the entity from `entities_` **before** calling `owned->shutdown_components()` handles the case where an entity's `on_shutdown()` spawns another entity or queues another destruction! Similarly, `World::clear()` loops `while (!entities_.empty())` moving each batch out before shutting down its entities, so even entities spawned *during* `clear()` are deterministically destroyed.

### Step 3.6: `PrefabRegistry` (Reusable Archetypes)

Rather than duplicating 15 lines of `add_component` calls every time you spawn an enemy or projectile, `PrefabRegistry` stores named builder lambdas:

```cpp
prefabs.register_prefab("Drone", [](tessel::Entity& e) {
    e.add_component<PosComp>(tessel::Vec3{0.0f, 1.0f, 0.0f});
    e.add_component<VelComp>(tessel::Vec3{2.0f, 0.0f, 0.0f});
});
tessel::Entity* drone = prefabs.instantiate(world, "Drone", "Drone_A", "Agent");
```

If `instance_name` is empty, `instantiate()` falls back to `prefab_name`; if the prefab is unregistered, it safely returns `nullptr`.

---

## 4. Pitfalls & Edge Cases Avoided

- **Self-removal inside `on_update()` causing UAF:** Prevented by `dispatch_depth_` + `deferred_garbage_` + `needs_compact_`.
- **Iterator invalidation when spawning entities during `update_all()` / `each()`:** Prevented by snapshotting `count` and looping by index.
- **Duplicate `add_component<T>()` creating ghost components:** Existing instance is shut down and replaced cleanly inside `components_` and `typed_map_`.
- **Spawning inside `World::clear()` leaking entities:** `clear()` loops until `entities_` is genuinely empty.
- **Destroying an entity twice in the same frame:** `find_if` in `flush_destroyed()` simply fails to find the already-erased ID on the second entry.

---

## 5. Putting It Together (`src/main.cpp` & Verification)

Lesson 04's `src/main.cpp` defines `PosComp` and `VelComp`, registers a `"Drone"` prefab, stamps out `"Drone_A"` and `"Drone_B"`, calls `world.init_all()`, runs `world.each<PosComp, VelComp>(...)` to advance positions by `vel * 0.5f` (printing `x=1`), and calls `world.clear()`.

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- `ecs_component_lifecycle_and_removal` — Verifies init/update/reverse-shutdown order, duplicate component replacement, `remove_component<T>()`, and reentrant removal during `on_update()`.
- `ecs_spawn_during_update` — Verifies spawning entities inside `on_update()` never invalidates iteration and initializes cleanly.
- `ecs_queries_and_prefabs` — Verifies `World::each<CompTs...>()` skips inactive/incomplete entities and `PrefabRegistry` stamps reusable archetypes.

---

## 6. Hands-On Exercises

1. **Parent-child transform hierarchy:** Add `u32 parent_id_ = 0;` to `Entity` and write a helper `world.find_children(parent_id)`. Once you reach Lesson 08, multiply `parent->world_matrix() * local_matrix()`.
2. **Pool-backed component storage:** Compare `std::unique_ptr<Component>` against an `ObjectPool<T>` (from Lesson 01) for a hot component type like particles or projectiles.
3. **Component enable toggle:** Add a test verifying `comp->set_enabled(false)` skips `on_update()` and `on_draw()` while keeping `has_component<T>()` true.

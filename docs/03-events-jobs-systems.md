# Lesson 03 — EventBus, JobSystem, Profiler, & SystemManager

- **Branch**: `tutorial-03-events-jobs-systems`
- **Previous**: [Lesson 02 — StringId & Generational Handles](02-string-id-and-handles.md)
- **Next**: [Lesson 04 — Components, ECS Queries, & Prefabs](04-components-and-ecs.md)
- **Prerequisites**: Lesson 02, `std::shared_ptr`/`std::weak_ptr`, `std::thread`, `std::mutex`, `std::condition_variable`, `std::future`, basic graph theory.

## Learning Objectives
1. Decouple engine subsystems with a **lifetime-safe RAII `EventBus`** that handles reentrant unsubscription and out-of-order destruction.
2. Parallelize CPU workloads across cores with a **`JobSystem`** that avoids nested-`parallel_for` deadlocks and propagates exceptions cleanly.
3. Measure per-pass timings across threads with an RAII **`Profiler`** (`TESSEL_PROFILE_SCOPE`).
4. Order subsystem startup and reverse shutdown automatically via **Kahn's topological sort** (`SystemManager`).

---

## 1. Orchestrating Subsystems Without Spaghetti

Once an engine grows past a few classes (Window, Input, Audio, Physics, Renderer, UI), direct coupling quickly turns into a tangled web:
- `Input` includes `Audio` just to play click sounds.
- `SampleHost` hard-codes initialization order by trial and error.
- Single-threaded loops leave 7 of 8 CPU cores sitting idle.
- Optimizing without timings means guessing where frame time goes.

Lesson 03 builds the four core infrastructure pieces that keep large engines clean and fast:

```text
                       +-----------------+
                       |  SystemManager  |  (Kahn topological init / reverse shutdown)
                       +--------+--------+
                                |
       +------------------------+------------------------+
       v                        v                        v
+--------------+        +---------------+        +---------------+
|   EventBus   |        |   JobSystem   |        |   Profiler    |
| (weak_ptr    |        | (worker pool  |        | (RAII scope + |
|  RAII subs)  |        |  parallel_for)|        |  mutex EMA)   |
+--------------+        +---------------+        +---------------+
```

Note that `CMakeLists.txt` adds `find_package(Threads REQUIRED)` and links `Threads::Threads` publicly on `tessel_core` so `std::thread` links properly on Linux/POSIX.

---

## 2. Step-by-Step Implementation

### Step 2.1: Lifetime-Safe `EventBus` (`include/tessel/core/event_bus.hpp`)

An event bus lets publishers broadcast strongly typed events (like `KeyTriggeredEvent` or `SampleScoreEvent`) without knowing who listens. Two notorious bugs plague naive C++ event buses:

1. **Use-after-free on destruction:** If a subscriber's RAII `Subscription` captures a raw `EventBus* this` and outlives the `EventBus`, its destructor writes to freed memory!
2. **Unsubscribing mid-publish:** If a listener destroys its own `Subscription` (or a sibling listener's) inside a callback during `publish()`, iterating directly over the listener vector invalidates iterators or fires a cancelled callback.

Tessel solves **both** with two levels of `std::shared_ptr`:

```text
EventBus
  listeners_: shared_ptr<ListenerMap>
                └── type_index -> vector<shared_ptr<Entry>>
                                            ├── id: u64
                                            ├── active: bool
                                            └── fn: function<void(const void*)>

Subscription (move-only RAII token)
  unsubscribe_ lambda captures:
    - weak_ptr<ListenerMap>  (safe if EventBus already died!)
    - weak_ptr<Entry>        (immediately flips entry->active = false!)
```

Look closely at how `subscribe()` and `publish()` cooperate:

```cpp
template <typename EventT>
[[nodiscard]] Subscription subscribe(std::function<void(const EventT&)> callback) {
    const auto tid = std::type_index(typeid(EventT));
    const u64 id = next_id_++;
    auto entry = std::make_shared<Entry>();
    entry->id = id;
    entry->active = true;
    entry->fn = [cb = std::move(callback)](const void* ptr) {
        cb(*static_cast<const EventT*>(ptr));
    };
    (*listeners_)[tid].push_back(entry);

    std::weak_ptr<ListenerMap> weak_map = listeners_;
    std::weak_ptr<Entry> weak_entry = entry;
    return Subscription([weak_map, weak_entry, tid, id]() {
        if (auto locked_entry = weak_entry.lock()) {
            locked_entry->active = false;
        }
        auto map = weak_map.lock();
        if (!map) return;
        auto it = map->find(tid);
        if (it == map->end()) return;
        auto& vec = it->second;
        vec.erase(std::remove_if(vec.begin(), vec.end(),
                                 [id](const std::shared_ptr<Entry>& e) { return e->id == id; }),
                  vec.end());
    });
}
```

And in `publish()`:

```cpp
auto copy = it->second; // Snapshot vector of shared_ptr<Entry>
for (const auto& entry : copy) {
    if (entry && entry->active) {
        entry->fn(&event);
    }
}
```

Look at everything this buys us:
- **`[[nodiscard]]` on `subscribe()`:** Forgetting to store the returned `Subscription` would destroy it at the semicolon and immediately unsubscribe! The compiler warns immediately.
- **Mutable lambda state preserved:** Because `copy` holds `shared_ptr<Entry>` rather than copying `std::function` objects, stateful callbacks keep a single instance of their state.
- **Instant cancellation mid-publish:** Even though `copy` still holds `entry`, flipping `entry->active = false` ensures a cancelled listener is skipped on the very same `publish()` pass.
- **Non-copyable `EventBus`:** Copying `EventBus` would share `listeners_` accidentally, so copy construction and copy assignment are deleted.

### Step 2.2: Worker-Thread `JobSystem` (`include/tessel/core/job_system.hpp` & `src/core/job_system.cpp`)

Spawning a new `std::thread` per task costs tens of microseconds. Instead, `JobSystem` creates a persistent pool of worker threads once at startup (defaulting to `max(1, hardware_concurrency() - 1)` to leave one core free for the main/render thread).

`submit()` wraps any callable and arguments in a `std::shared_ptr<std::packaged_task<ReturnT()>>` (since `std::function` requires copyable targets, whereas `std::packaged_task` is move-only), pushes it into the queue under `mutex_`, notifies one worker via `cv_`, and returns the `std::future<ReturnT>`.

`parallel_for(count, fn)` splits work into chunks across workers — with **two critical safeguards**:

```cpp
namespace {
thread_local const JobSystem* g_active_job_system = nullptr;

struct ActivePoolGuard {
    const JobSystem* prev;
    explicit ActivePoolGuard(const JobSystem* pool) : prev(g_active_job_system) {
        g_active_job_system = pool;
    }
    ~ActivePoolGuard() {
        g_active_job_system = prev;
    }
};
} // namespace
```

1. **Nested `parallel_for` deadlock prevention:** Imagine all 4 workers are currently inside an outer `parallel_for`, and each calls an inner `parallel_for` that pushes subtasks and blocks on `f.get()`. Because zero free workers remain to execute those subtasks, the pool **deadlocks forever**. Checking `if (g_active_job_system == this || count < num_workers * 4 || num_workers == 1)` runs nested (or tiny) loops **inline** on the calling thread!
2. **Drain all futures before rethrowing:** If chunk 1 throws an exception while chunks 2 and 3 are still running on workers referencing local stack variables (`&fn`), returning immediately from `parallel_for()` would destroy `fn` while workers still call it! So we catch each future's exception into `first_exc`, **wait for every future to finish**, and only then `std::rethrow_exception(first_exc)`.

### Step 2.3: Thread-Safe RAII `Profiler` (`include/tessel/core/profiler.hpp` & `src/core/profiler.cpp`)

`ProfileScope` captures `std::chrono::steady_clock::now()` in its constructor and records elapsed milliseconds automatically in its destructor — even on early returns or exceptions:

```cpp
#define TESSEL_CONCAT_INNER(a, b) a##b
#define TESSEL_CONCAT(a, b) TESSEL_CONCAT_INNER(a, b)
#define TESSEL_PROFILE_SCOPE(name) ::tessel::ProfileScope TESSEL_CONCAT(_tessel_prof_, __LINE__)(name)
```

Notice the two-level macro indirection: `TESSEL_CONCAT_INNER` forces `__LINE__` to expand to a line number (e.g. `42`) *before* token pasting produces `_tessel_prof_42`.

`Profiler::instance()` protects its `entries_` map with a `std::mutex`, tracks `last_ms`, `max_ms`, `samples`, and an exponential moving average (`avg_ms = avg_ms * 0.9 + ms * 0.1`). Both `find(name)` (returning `std::optional<ProfileEntry>`) and `entries()` (returning a sorted `std::vector<ProfileEntry>`) return **by value** so UI code (like Lesson 12's editor) never holds a dangling pointer across threads.

### Step 2.4: Topological `SystemManager` (`include/tessel/core/system_manager.hpp` & `src/core/system_manager.cpp`)

Suppose `Renderer` depends on `Platform`, and `Audio` is independent:

```text
  Platform <---depends--- Renderer        Audio (independent)

  in_degree: Platform=0, Audio=0, Renderer=1
  Init order (FIFO Kahn's):  [Platform, Audio, Renderer]
  Shutdown order (reverse):  [Renderer, Audio, Platform]
```

**Kahn's algorithm** in `resolve_order()` runs in `O(V + E)`:
1. Initialize `in_degree[id] = 0` for every registered system.
2. For each declared dependency `dep -> req`:
   - If `req` was never registered, log an error and **return `false`** (fail fast instead of silently ignoring a missing prerequisite!).
   - Otherwise append `dep` to `dependents[req]` and increment `in_degree[dep]`.
3. Push all systems with `in_degree == 0` into a queue in `registration_order_` (deterministic tie-breaking!).
4. Pop each system `cur`, append to `sorted_order_`, and decrement `in_degree` of its dependents; push any that drop to `0`.
5. **Cycle detection:** If `sorted_order_.size() != registration_order_.size()`, a cycle exists (`A -> B -> A`), so log an error and return `false`.

Also note `add_system<T>()`:

```cpp
auto [it, inserted] = systems_.emplace(id, std::move(ptr));
if (inserted) {
    registration_order_.push_back(id);
} else {
    it->second = std::move(ptr);
}
```

Checking `inserted` prevents duplicate entries in `registration_order_` when replacing an existing system — otherwise `sorted_order_.size() != registration_order_.size()` would trigger a **false cycle detection error**!

---

## 3. Pitfalls & Edge Cases Avoided

- **Forgetting to store `Subscription`:** Caught at compile time with `[[nodiscard]]`.
- **EventBus destroyed before a `Subscription`:** Safe because the unsubscribe lambda locks a `std::weak_ptr<ListenerMap>`.
- **Nested `parallel_for()` starvation:** Avoided via `thread_local g_active_job_system` inline fallback.
- **Dangling capture `&fn` on worker exception:** All futures are awaited before `std::rethrow_exception(first_exc)`.
- **Duplicate `add_system<T>()` false cycle:** Avoided by checking `systems_.emplace(...).second`.
- **Missing dependency silently skipped:** `resolve_order()` checks `systems_.find(req) == systems_.end()` and fails loudly.

---

## 4. Putting It Together (`src/main.cpp` & Verification)

Lesson 03's `src/main.cpp` registers `LogSystem` and `RenderStub`, declares `RenderStub` depends on `LogSystem`, initializes in topological order (`LogSystem` then `RenderStub`), runs a 4-worker `parallel_for` computing `sum(0..999) = 499500` inside `TESSEL_PROFILE_SCOPE("ParallelSum")`, prints the measured time, and shuts down in reverse order (`RenderStub` then `LogSystem`).

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- `event_bus` — Verifies publish/subscribe delivery, multiple listeners, and unsubscription.
- `event_bus_lifetime` — Verifies destroying `EventBus` *before* a `Subscription` (and unsubscribing inside a callback) causes zero crash or stale dispatch.
- `job_system` — Verifies `submit()` futures, `parallel_for()` accuracy, nested `parallel_for()` safety, and exception propagation.
- `profiler_scopes` — Verifies `TESSEL_PROFILE_SCOPE` records timing samples and `find()` returns `std::optional<ProfileEntry>`.
- `system_manager` — Verifies dependency init order, reverse shutdown order, missing-dependency failure, and cycle detection.
- `system_manager_duplicate` — Verifies replacing a system with `add_system<T>()` does not corrupt `registration_order_`.

---

## 5. Hands-On Exercises

1. **Frame timing ring buffer:** Extend `ProfileEntry` in `include/tessel/core/profiler.hpp` with `std::array<f32, 120> history{}` and a write index so Lesson 12's editor can draw `ImGui::PlotLines` sparklines.
2. **Typed event statistics:** Add a `listener_count<EventT>()` helper on `EventBus` returning the number of active listeners for a given event type.
3. **Stress-test `JobSystem`:** Submit 1,000 small tasks that each run a nested `parallel_for(64, ...)` and assert every result matches the serial sum.

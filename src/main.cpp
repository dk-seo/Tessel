#include "tessel/core/memory.hpp"
#include "tessel/core/types.hpp"

#include <iostream>

struct Particle {
    tessel::Vec3 pos{0.0f};
    tessel::f32 life = 1.0f;
};

int main() {
    tessel::log_msg(tessel::LogLevel::Info, "Lesson 01: Memory Manager (LinearAllocator & ObjectPool)");

    tessel::LinearAllocator frame_arena(1024);
    auto m = frame_arena.mark();
    auto* temp = frame_arena.allocate_array<tessel::f32>(32);
    temp[0] = 42.0f;
    std::cout << "  arena used=" << frame_arena.used() << "B peak=" << frame_arena.peak_used() << "B\n";
    frame_arena.rewind(m);

    tessel::ObjectPool<Particle> pool(4);
    Particle* a = pool.create(tessel::Vec3{1, 2, 3}, 0.5f);
    Particle* b = pool.create(tessel::Vec3{4, 5, 6}, 1.0f);
    std::cout << "  pool active=" << pool.active_count() << " pages=" << pool.page_count() << '\n';
    pool.destroy(a);
    pool.destroy(b);
    std::cout << "  pool active after destroy=" << pool.active_count() << '\n';
    return 0;
}

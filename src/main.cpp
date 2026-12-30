#include "tessel/core/handle.hpp"
#include "tessel/core/string_id.hpp"
#include "tessel/core/types.hpp"

#include <iostream>

int main() {
    using namespace tessel::literals;
    tessel::log_msg(tessel::LogLevel::Info, "Lesson 02: StringId, Interner, & Generational HandlePool");

    auto id = tessel::intern_string("PlayerMesh");
    std::cout << "  \"PlayerMesh\"_sid = " << id.value()
              << " resolved=\"" << tessel::StringInterner::instance().resolve(id) << "\"\n";

    tessel::HandlePool<int> pool;
    auto h1 = pool.create(42);
    pool.destroy(h1);
    auto h2 = pool.create(99);
    std::cout << "  stale h1 valid=" << pool.is_valid(h1)
              << " fresh h2 valid=" << pool.is_valid(h2)
              << " val=" << *pool.get(h2) << '\n';
    return 0;
}

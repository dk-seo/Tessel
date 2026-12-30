#include "tessel/core/clock.hpp"
#include "tessel/core/types.hpp"

#include <iostream>
#include <thread>

int main() {
    tessel::Clock clock(1.0 / 60.0);
    tessel::log_msg(tessel::LogLevel::Info, "Lesson 00: CMake Setup & Fixed-Timestep Clock");

    for (int frame = 0; frame < 5; ++frame) {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        clock.tick();
        int steps = 0;
        while (clock.consume_fixed_step()) {
            ++steps;
        }
        std::cout << "  frame=" << frame << " dt=" << clock.delta_time()
                  << "s steps=" << steps << " fps=" << clock.fps() << '\n';
    }
    return 0;
}

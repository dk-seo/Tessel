#include "tessel/core/audio.hpp"
#include "tessel/core/collision.hpp"
#include "tessel/core/types.hpp"

#include <iostream>

int main() {
    tessel::log_msg(tessel::LogLevel::Info, "Lesson 06: 3D Collision, Ray Picking, & AudioSystem");
    tessel::Sphere s{{0, 0, 0}, 1.0f};
    tessel::Ray r{{0, 0, 5}, {0, 0, -1}};
    auto t = r.intersect_sphere(s);
    std::cout << "  ray->sphere hit=" << t.has_value() << " t=" << (t ? *t : -1.0f) << '\n';
    tessel::AudioSystem audio;
    audio.set_volume(tessel::AudioChannel::Effect, 0.5f);
    std::cout << "  audio volume=" << audio.get_volume(tessel::AudioChannel::Effect) << '\n';
    return 0;
}

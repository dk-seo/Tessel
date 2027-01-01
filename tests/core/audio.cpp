#include "test_harness.hpp"
#include "tessel/core/audio.hpp"

TESSEL_TEST("core.audio", AudioHeadlessSafety) {
    tessel::AudioSystem audio;
    audio.set_volume(tessel::AudioChannel::BGM, 0.3f);
    EXPECT_NEAR(audio.get_volume(tessel::AudioChannel::BGM), 0.3f, 1e-4f);
    EXPECT_FALSE(audio.is_playing(tessel::AudioChannel::BGM));
}

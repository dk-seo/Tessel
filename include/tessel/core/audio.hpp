#pragma once

#include "tessel/core/system_manager.hpp"
#include "tessel/core/types.hpp"

#include <array>
#include <memory>
#include <string>

namespace tessel {

enum class AudioChannel {
    BGM = 0,
    Song = 1,
    Effect = 2,
    Count = 3
};

class AudioSystem : public ISystem {
public:
    AudioSystem();
    ~AudioSystem() override;

    std::string name() const override { return "AudioSystem"; }
    void init() override;
    void shutdown() override;

    void set_base_directory(const std::string& dir);
    bool is_available() const { return available_; }

    bool play(AudioChannel channel, const std::string& filepath, bool loop = false);
    void pause(AudioChannel channel, bool paused);
    void stop(AudioChannel channel);
    void stop_all();
    void set_volume(AudioChannel channel, f32 volume);
    f32 get_volume(AudioChannel channel) const;
    bool is_playing(AudioChannel channel) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool available_ = false;
    std::string base_dir_;
    std::array<f32, static_cast<std::size_t>(AudioChannel::Count)> volumes_{0.4f, 0.75f, 0.7f};
};

} // namespace tessel

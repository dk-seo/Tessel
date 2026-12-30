#include "tessel/core/audio.hpp"

#include "miniaudio.h"

#include <filesystem>

namespace tessel {

struct AudioSystem::Impl {
    ma_engine engine{};
    bool engine_ready = false;
    std::array<ma_sound, static_cast<std::size_t>(AudioChannel::Count)> sounds{};
    std::array<bool, static_cast<std::size_t>(AudioChannel::Count)> loaded{false, false, false};
};

AudioSystem::AudioSystem() : impl_(std::make_unique<Impl>()) {}

AudioSystem::~AudioSystem() {
    shutdown();
}

void AudioSystem::init() {
    if (available_) {
        return;
    }
    ma_engine_config cfg = ma_engine_config_init();
    const ma_result res = ma_engine_init(&cfg, &impl_->engine);
    if (res != MA_SUCCESS) {
        log_msg(LogLevel::Warn, "AudioSystem: no audio device available, running silent.");
        available_ = false;
        impl_->engine_ready = false;
        return;
    }
    impl_->engine_ready = true;
    available_ = true;
}

void AudioSystem::shutdown() {
    if (!impl_ || !impl_->engine_ready) {
        return;
    }
    stop_all();
    ma_engine_uninit(&impl_->engine);
    impl_->engine_ready = false;
    available_ = false;
}

void AudioSystem::set_base_directory(const std::string& dir) {
    base_dir_ = dir;
}

bool AudioSystem::play(AudioChannel channel, const std::string& filepath, bool loop) {
    if (!available_ || !impl_->engine_ready) {
        return false;
    }
    const auto idx = static_cast<std::size_t>(channel);
    if (idx >= static_cast<std::size_t>(AudioChannel::Count)) {
        return false;
    }

    std::string full_path = filepath;
    if (!std::filesystem::exists(full_path) && !base_dir_.empty()) {
        const auto candidate = std::filesystem::path(base_dir_) / filepath;
        if (std::filesystem::exists(candidate)) {
            full_path = candidate.string();
        }
    }
    if (!std::filesystem::exists(full_path)) {
        log_msg(LogLevel::Warn, "AudioSystem: file not found: " + full_path);
        return false;
    }

    if (impl_->loaded[idx]) {
        ma_sound_uninit(&impl_->sounds[idx]);
        impl_->loaded[idx] = false;
    }

    ma_uint32 flags = (channel == AudioChannel::BGM || channel == AudioChannel::Song)
                          ? MA_SOUND_FLAG_STREAM
                          : MA_SOUND_FLAG_DECODE;

    if (ma_sound_init_from_file(&impl_->engine, full_path.c_str(), flags, nullptr, nullptr, &impl_->sounds[idx]) != MA_SUCCESS) {
        log_msg(LogLevel::Warn, "AudioSystem: failed to load sound: " + full_path);
        return false;
    }

    impl_->loaded[idx] = true;
    ma_sound_set_looping(&impl_->sounds[idx], loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_volume(&impl_->sounds[idx], volumes_[idx]);
    ma_sound_start(&impl_->sounds[idx]);
    return true;
}

void AudioSystem::pause(AudioChannel channel, bool paused) {
    if (!available_) return;
    const auto idx = static_cast<std::size_t>(channel);
    if (idx >= static_cast<std::size_t>(AudioChannel::Count)) return;
    if (!impl_->loaded[idx]) return;
    if (paused) {
        ma_sound_stop(&impl_->sounds[idx]);
    } else {
        ma_sound_start(&impl_->sounds[idx]);
    }
}

void AudioSystem::stop(AudioChannel channel) {
    if (!available_) return;
    const auto idx = static_cast<std::size_t>(channel);
    if (idx >= static_cast<std::size_t>(AudioChannel::Count)) return;
    if (!impl_->loaded[idx]) return;
    ma_sound_stop(&impl_->sounds[idx]);
    ma_sound_uninit(&impl_->sounds[idx]);
    impl_->loaded[idx] = false;
}

void AudioSystem::stop_all() {
    for (std::size_t i = 0; i < static_cast<std::size_t>(AudioChannel::Count); ++i) {
        stop(static_cast<AudioChannel>(i));
    }
}

void AudioSystem::set_volume(AudioChannel channel, f32 volume) {
    const auto idx = static_cast<std::size_t>(channel);
    if (idx >= static_cast<std::size_t>(AudioChannel::Count)) return;
    volumes_[idx] = volume;
    if (available_ && impl_->loaded[idx]) {
        ma_sound_set_volume(&impl_->sounds[idx], volume);
    }
}

f32 AudioSystem::get_volume(AudioChannel channel) const {
    const auto idx = static_cast<std::size_t>(channel);
    if (idx >= static_cast<std::size_t>(AudioChannel::Count)) return 0.0f;
    return volumes_[idx];
}

bool AudioSystem::is_playing(AudioChannel channel) const {
    if (!available_) return false;
    const auto idx = static_cast<std::size_t>(channel);
    if (idx >= static_cast<std::size_t>(AudioChannel::Count)) return false;
    if (!impl_->loaded[idx]) return false;
    return ma_sound_is_playing(&impl_->sounds[idx]) == MA_TRUE;
}

} // namespace tessel

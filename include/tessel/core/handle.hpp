#pragma once

#include "tessel/core/types.hpp"

#include <cassert>
#include <optional>
#include <utility>
#include <vector>

namespace tessel {

template <typename Tag>
struct Handle {
    u32 index = 0;
    u32 generation = 0;

    bool valid() const { return generation != 0; }
    bool operator==(const Handle& other) const = default;
};

template <typename T, typename Tag = T>
class HandlePool {
public:
    using HandleType = Handle<Tag>;

    template <typename... Args>
    HandleType create(Args&&... args) {
        u32 idx = 0;
        if (!free_list_.empty()) {
            idx = free_list_.back();
            auto& slot = slots_[idx];
            slot.value.emplace(std::forward<Args>(args)...);
            free_list_.pop_back();
            slot.alive = true;
            ++live_count_;
            return HandleType{idx, slot.generation};
        }

        idx = static_cast<u32>(slots_.size());
        Slot slot;
        slot.generation = 1;
        slot.alive = true;
        slot.value.emplace(std::forward<Args>(args)...);
        slots_.push_back(std::move(slot));
        ++live_count_;
        return HandleType{idx, slots_[idx].generation};
    }

    bool is_valid(HandleType handle) const {
        if (!handle.valid() || handle.index >= slots_.size()) {
            return false;
        }
        const auto& slot = slots_[handle.index];
        return slot.alive && slot.generation == handle.generation;
    }

    T* get(HandleType handle) {
        if (!is_valid(handle)) {
            return nullptr;
        }
        auto& val = slots_[handle.index].value;
        return val ? &*val : nullptr;
    }

    const T* get(HandleType handle) const {
        if (!is_valid(handle)) {
            return nullptr;
        }
        const auto& val = slots_[handle.index].value;
        return val ? &*val : nullptr;
    }

    bool destroy(HandleType handle) {
        if (!is_valid(handle)) {
            return false;
        }
        free_list_.reserve(free_list_.size() + 1);
        auto& slot = slots_[handle.index];
        slot.alive = false;
        slot.generation = (slot.generation + 1 == 0) ? 1 : (slot.generation + 1);
        slot.value.reset();
        free_list_.push_back(handle.index);
        --live_count_;
        return true;
    }

    void clear() {
        free_list_.clear();
        free_list_.reserve(slots_.size());
        for (std::size_t i = slots_.size(); i > 0; --i) {
            auto& slot = slots_[i - 1];
            slot.alive = false;
            slot.generation = (slot.generation + 1 == 0) ? 1 : (slot.generation + 1);
            slot.value.reset();
            free_list_.push_back(static_cast<u32>(i - 1));
        }
        live_count_ = 0;
    }

    std::size_t size() const { return live_count_; }

private:
    struct Slot {
        std::optional<T> value;
        u32 generation = 1;
        bool alive = false;
    };

    std::vector<Slot> slots_;
    std::vector<u32> free_list_;
    std::size_t live_count_ = 0;
};

} // namespace tessel

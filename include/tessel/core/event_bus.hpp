#pragma once

#include "tessel/core/types.hpp"

#include <algorithm>
#include <functional>
#include <memory>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace tessel {

class EventBus {
public:
    EventBus() = default;
    EventBus(const EventBus&) = delete;
    EventBus& operator=(const EventBus&) = delete;

    class Subscription {
    public:
        Subscription() = default;
        Subscription(std::function<void()> unsubscribe) : unsubscribe_(std::move(unsubscribe)) {}
        ~Subscription() { reset(); }

        Subscription(const Subscription&) = delete;
        Subscription& operator=(const Subscription&) = delete;

        Subscription(Subscription&& other) noexcept : unsubscribe_(std::move(other.unsubscribe_)) {
            other.unsubscribe_ = nullptr;
        }
        Subscription& operator=(Subscription&& other) noexcept {
            if (this != &other) {
                reset();
                unsubscribe_ = std::move(other.unsubscribe_);
                other.unsubscribe_ = nullptr;
            }
            return *this;
        }

        void reset() {
            if (unsubscribe_) {
                unsubscribe_();
                unsubscribe_ = nullptr;
            }
        }

    private:
        std::function<void()> unsubscribe_;
    };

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

    template <typename EventT>
    void publish(const EventT& event) const {
        if (!listeners_) return;
        const auto tid = std::type_index(typeid(EventT));
        auto it = listeners_->find(tid);
        if (it == listeners_->end()) return;
        auto copy = it->second;
        for (const auto& entry : copy) {
            if (entry && entry->active) {
                entry->fn(&event);
            }
        }
    }

    void clear() {
        if (!listeners_) return;
        for (auto& [_, vec] : *listeners_) {
            for (auto& entry : vec) {
                if (entry) entry->active = false;
            }
        }
        listeners_->clear();
    }

private:
    struct Entry {
        u64 id = 0;
        bool active = true;
        std::function<void(const void*)> fn;
    };

    using ListenerMap = std::unordered_map<std::type_index, std::vector<std::shared_ptr<Entry>>>;

    std::shared_ptr<ListenerMap> listeners_ = std::make_shared<ListenerMap>();
    u64 next_id_ = 1;
};

} // namespace tessel

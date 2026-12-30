#pragma once

#include "tessel/core/types.hpp"

#include <memory>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace tessel {

class ISystem {
public:
    virtual ~ISystem() = default;
    virtual std::string name() const = 0;
    virtual void init() {}
    virtual void update(f32 /*dt*/) {}
    virtual void shutdown() {}
};

class SystemManager {
public:
    template <typename T, typename... Args>
    T* add_system(Args&&... args) {
        const auto id = std::type_index(typeid(T));
        auto ptr = std::make_unique<T>(std::forward<Args>(args)...);
        T* raw = ptr.get();
        auto [it, inserted] = systems_.emplace(id, std::move(ptr));
        if (inserted) {
            registration_order_.push_back(id);
        } else {
            it->second = std::move(ptr);
        }
        return raw;
    }

    template <typename T>
    T* get_system() const {
        auto it = systems_.find(std::type_index(typeid(T)));
        if (it == systems_.end()) {
            return nullptr;
        }
        return static_cast<T*>(it->second.get());
    }

    // Dependent initializes AFTER Dependency
    template <typename DependentT, typename DependencyT>
    void add_dependency() {
        const auto dep = std::type_index(typeid(DependentT));
        const auto req = std::type_index(typeid(DependencyT));
        dependencies_[dep].insert(req);
    }

    bool resolve_order();
    bool init_all();
    void update_all(f32 dt);
    void shutdown_all();

    const std::vector<std::type_index>& init_order() const { return sorted_order_; }

private:
    std::unordered_map<std::type_index, std::unique_ptr<ISystem>> systems_;
    std::unordered_map<std::type_index, std::unordered_set<std::type_index>> dependencies_;
    std::vector<std::type_index> registration_order_;
    std::vector<std::type_index> sorted_order_;
    bool initialized_ = false;
};

} // namespace tessel

#include "tessel/core/system_manager.hpp"

#include <queue>

namespace tessel {

bool SystemManager::resolve_order() {
    sorted_order_.clear();

    std::unordered_map<std::type_index, std::size_t> in_degree;
    std::unordered_map<std::type_index, std::vector<std::type_index>> dependents;

    for (const auto& id : registration_order_) {
        in_degree[id] = 0;
    }

    for (const auto& [dep, reqs] : dependencies_) {
        if (systems_.find(dep) == systems_.end()) {
            continue;
        }
        for (const auto& req : reqs) {
            if (systems_.find(req) == systems_.end()) {
                log_msg(LogLevel::Error, "SystemManager: missing required dependency!");
                return false;
            }
            dependents[req].push_back(dep);
            ++in_degree[dep];
        }
    }

    std::queue<std::type_index> q;
    for (const auto& id : registration_order_) {
        if (in_degree[id] == 0) {
            q.push(id);
        }
    }

    while (!q.empty()) {
        const auto cur = q.front();
        q.pop();
        sorted_order_.push_back(cur);

        auto it = dependents.find(cur);
        if (it != dependents.end()) {
            for (const auto& next : it->second) {
                if (--in_degree[next] == 0) {
                    q.push(next);
                }
            }
        }
    }

    if (sorted_order_.size() != registration_order_.size()) {
        log_msg(LogLevel::Error, "SystemManager: cyclic dependency detected!");
        return false;
    }
    return true;
}

bool SystemManager::init_all() {
    if (!resolve_order()) {
        return false;
    }
    for (const auto& id : sorted_order_) {
        systems_[id]->init();
    }
    initialized_ = true;
    return true;
}

void SystemManager::update_all(f32 dt) {
    if (!initialized_) {
        return;
    }
    for (const auto& id : sorted_order_) {
        systems_[id]->update(dt);
    }
}

void SystemManager::shutdown_all() {
    if (!initialized_) {
        return;
    }
    for (auto it = sorted_order_.rbegin(); it != sorted_order_.rend(); ++it) {
        systems_[*it]->shutdown();
    }
    initialized_ = false;
}

} // namespace tessel

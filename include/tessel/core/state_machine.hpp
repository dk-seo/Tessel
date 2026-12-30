#pragma once

#include "tessel/core/types.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace tessel {

class IGameState {
public:
    virtual ~IGameState() = default;
    virtual std::string name() const = 0;

    virtual void on_enter() {}
    virtual void on_exit() {}
    virtual void on_pause() {}
    virtual void on_resume() {}
    virtual void on_update(f32 /*dt*/) {}
    virtual void on_draw(f32 /*dt*/) {}

    // When true, states below this one also receive update() / draw().
    virtual bool transparent_update() const { return false; }
    virtual bool transparent_draw() const { return false; }
};

// Deferred-transition game state stack (safe to push/pop/replace mid-update).
class StateStack {
public:
    StateStack() = default;
    ~StateStack();

    StateStack(const StateStack&) = delete;
    StateStack& operator=(const StateStack&) = delete;

    template <typename T, typename... Args>
    void push(Args&&... args) {
        push(std::make_unique<T>(std::forward<Args>(args)...));
    }

    void push(std::unique_ptr<IGameState> state);
    void pop();

    template <typename T, typename... Args>
    void replace(Args&&... args) {
        replace(std::make_unique<T>(std::forward<Args>(args)...));
    }

    void replace(std::unique_ptr<IGameState> state);
    void clear();

    void apply_pending();
    void update(f32 dt);
    void draw(f32 dt);

    bool empty() const noexcept { return stack_.empty(); }
    std::size_t size() const noexcept { return stack_.size(); }
    IGameState* top() const noexcept { return stack_.empty() ? nullptr : stack_.back().get(); }

private:
    enum class ActionType { Push, Pop, Replace, Clear };

    struct PendingAction {
        ActionType type;
        std::unique_ptr<IGameState> state;
    };

    std::vector<std::unique_ptr<IGameState>> stack_;
    std::vector<PendingAction> pending_;
};

} // namespace tessel

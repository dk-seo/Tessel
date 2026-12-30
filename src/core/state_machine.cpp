#include "tessel/core/state_machine.hpp"

namespace tessel {

StateStack::~StateStack() {
    pending_.clear();
    while (!stack_.empty()) {
        auto state = std::move(stack_.back());
        stack_.pop_back();
        state->on_exit();
    }
    pending_.clear();
}

void StateStack::push(std::unique_ptr<IGameState> state) {
    if (!state) {
        return;
    }
    pending_.push_back(PendingAction{ActionType::Push, std::move(state)});
}

void StateStack::pop() {
    pending_.push_back(PendingAction{ActionType::Pop, nullptr});
}

void StateStack::replace(std::unique_ptr<IGameState> state) {
    if (!state) {
        pop();
        return;
    }
    pending_.push_back(PendingAction{ActionType::Replace, std::move(state)});
}

void StateStack::clear() {
    pending_.push_back(PendingAction{ActionType::Clear, nullptr});
}

void StateStack::apply_pending() {
    while (!pending_.empty()) {
        std::vector<PendingAction> batch;
        batch.swap(pending_);

        for (auto& action : batch) {
            switch (action.type) {
                case ActionType::Push:
                    if (!stack_.empty()) {
                        stack_.back()->on_pause();
                    }
                    stack_.push_back(std::move(action.state));
                    stack_.back()->on_enter();
                    break;

                case ActionType::Pop:
                    if (!stack_.empty()) {
                        stack_.back()->on_exit();
                        stack_.pop_back();
                    }
                    if (!stack_.empty()) {
                        stack_.back()->on_resume();
                    }
                    break;

                case ActionType::Replace:
                    if (!stack_.empty()) {
                        stack_.back()->on_exit();
                        stack_.pop_back();
                    }
                    // Replace intentionally skips on_resume() on the underlying state.
                    stack_.push_back(std::move(action.state));
                    stack_.back()->on_enter();
                    break;

                case ActionType::Clear:
                    while (!stack_.empty()) {
                        stack_.back()->on_exit();
                        stack_.pop_back();
                    }
                    break;
            }
        }
    }
}

void StateStack::update(f32 dt) {
    apply_pending();
    for (std::size_t i = stack_.size(); i > 0; --i) {
        IGameState* state = stack_[i - 1].get();
        state->on_update(dt);
        if (!state->transparent_update()) {
            break;
        }
    }
    apply_pending();
}

void StateStack::draw(f32 dt) {
    if (stack_.empty()) {
        return;
    }
    std::size_t start = stack_.size() - 1;
    while (start > 0 && stack_[start]->transparent_draw()) {
        --start;
    }
    for (std::size_t i = start; i < stack_.size(); ++i) {
        stack_[i]->on_draw(dt);
    }
}

} // namespace tessel

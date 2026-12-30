#pragma once

#include "tessel/core/types.hpp"

#include <functional>
#include <memory>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace tessel {

class Entity;
class World;

class Component {
public:
    virtual ~Component() = default;
    virtual std::string type_name() const = 0;

    virtual void on_init() {}
    virtual void on_update(f32 /*dt*/) {}
    virtual void on_draw(f32 /*dt*/) {}
    virtual void on_shutdown() {}

    Entity* owner() const { return owner_; }
    bool enabled() const { return enabled_; }
    void set_enabled(bool e) { enabled_ = e; }

private:
    Entity* owner_ = nullptr;
    bool enabled_ = true;
    friend class Entity;
};

class Entity {
public:
    u32 id() const { return id_; }
    const std::string& name() const { return name_; }
    void set_name(std::string n) { name_ = std::move(n); }
    const std::string& tag() const { return tag_; }
    void set_tag(std::string t) { tag_ = std::move(t); }
    bool active() const { return active_; }
    void set_active(bool a) { active_ = a; }

    template <typename T, typename... Args>
    T* add_component(Args&&... args) {
        auto comp = std::make_unique<T>(std::forward<Args>(args)...);
        comp->owner_ = this;
        T* raw = comp.get();
        const auto tid = std::type_index(typeid(T));
        auto it = typed_map_.find(tid);
        if (it != typed_map_.end()) {
            Component* old_ptr = it->second;
            it->second = raw;
            for (auto& slot : components_) {
                if (slot && slot.get() == old_ptr) {
                    std::unique_ptr<Component> old_comp = std::move(slot);
                    slot = std::move(comp);
                    old_comp->on_shutdown();
                    if (dispatch_depth_ > 0) {
                        deferred_garbage_.push_back(std::move(old_comp));
                    }
                    return raw;
                }
            }
        }
        typed_map_[tid] = raw;
        components_.push_back(std::move(comp));
        return raw;
    }

    template <typename T>
    T* get_component() const {
        auto it = typed_map_.find(std::type_index(typeid(T)));
        if (it == typed_map_.end()) {
            return nullptr;
        }
        return static_cast<T*>(it->second);
    }

    template <typename T>
    bool has_component() const {
        return typed_map_.find(std::type_index(typeid(T))) != typed_map_.end();
    }

    template <typename T>
    bool remove_component() {
        const auto tid = std::type_index(typeid(T));
        auto it = typed_map_.find(tid);
        if (it == typed_map_.end()) {
            return false;
        }
        Component* ptr = it->second;
        typed_map_.erase(it);
        for (auto cit = components_.begin(); cit != components_.end(); ++cit) {
            if (*cit && cit->get() == ptr) {
                std::unique_ptr<Component> old_comp = std::move(*cit);
                if (dispatch_depth_ == 0) {
                    components_.erase(cit);
                } else {
                    needs_compact_ = true;
                }
                old_comp->on_shutdown();
                if (dispatch_depth_ > 0) {
                    deferred_garbage_.push_back(std::move(old_comp));
                }
                return true;
            }
        }
        return false;
    }

    Component* get_component_by_name(const std::string& type_name) const;
    const std::vector<std::unique_ptr<Component>>& components() const { return components_; }

    void init_components();
    void update_components(f32 dt);
    void draw_components(f32 dt);
    void shutdown_components();

private:
    Entity(u32 id, std::string name, std::string tag)
        : id_(id), name_(std::move(name)), tag_(std::move(tag)) {}

    void compact_components();

    u32 id_ = 0;
    std::string name_;
    std::string tag_;
    bool active_ = true;
    u32 dispatch_depth_ = 0;
    bool needs_compact_ = false;
    std::vector<std::unique_ptr<Component>> components_;
    std::vector<std::unique_ptr<Component>> deferred_garbage_;
    std::unordered_map<std::type_index, Component*> typed_map_;

    friend class World;
};

class World {
public:
    Entity* create_entity(const std::string& name, const std::string& tag = "");
    Entity* find_by_name(const std::string& name) const;
    Entity* find_by_id(u32 id) const;
    std::vector<Entity*> find_by_tag(const std::string& tag) const;

    void destroy_entity(u32 id);
    void flush_destroyed();

    void init_all();
    void update_all(f32 dt);
    void draw_all(f32 dt);
    void clear();

    // Index-safe query over active entities containing all specified components.
    template <typename... CompTs, typename Fn>
    void each(Fn&& fn) {
        const std::size_t count = entities_.size();
        for (std::size_t i = 0; i < count && i < entities_.size(); ++i) {
            Entity* e = entities_[i].get();
            if (!e->active()) {
                continue;
            }
            if ((e->has_component<CompTs>() && ...)) {
                fn(*e, *e->get_component<CompTs>()...);
            }
        }
    }

    const std::vector<std::unique_ptr<Entity>>& entities() const { return entities_; }

private:
    u32 next_id_ = 1;
    std::vector<std::unique_ptr<Entity>> entities_;
    std::vector<u32> pending_destroy_;
};

// Archetype/prefab factory mapping template names to entity builder callbacks.
class PrefabRegistry {
public:
    using BuilderFn = std::function<void(Entity&)>;

    void register_prefab(std::string name, BuilderFn builder);
    bool has_prefab(const std::string& name) const;
    Entity* instantiate(World& world,
                        const std::string& prefab_name,
                        const std::string& instance_name = "",
                        const std::string& tag = "") const;
    void clear();

private:
    std::unordered_map<std::string, BuilderFn> builders_;
};

} // namespace tessel

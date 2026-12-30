#include "tessel/core/ecs.hpp"

#include <algorithm>

namespace tessel {

void Entity::compact_components() {
    if (needs_compact_) {
        components_.erase(
            std::remove_if(components_.begin(), components_.end(),
                           [](const std::unique_ptr<Component>& c) { return !c; }),
            components_.end());
        needs_compact_ = false;
    }
    deferred_garbage_.clear();
}

Component* Entity::get_component_by_name(const std::string& type_name) const {
    for (const auto& comp : components_) {
        if (comp && comp->type_name() == type_name) {
            return comp.get();
        }
    }
    return nullptr;
}

void Entity::init_components() {
    struct Guard {
        Entity* self;
        explicit Guard(Entity* s) : self(s) { ++self->dispatch_depth_; }
        ~Guard() {
            if (--self->dispatch_depth_ == 0) {
                self->compact_components();
            }
        }
    } guard(this);

    const std::size_t count = components_.size();
    for (std::size_t i = 0; i < count && i < components_.size(); ++i) {
        if (Component* comp = components_[i].get()) {
            comp->on_init();
        }
    }
}

void Entity::update_components(f32 dt) {
    if (!active_) return;
    struct Guard {
        Entity* self;
        explicit Guard(Entity* s) : self(s) { ++self->dispatch_depth_; }
        ~Guard() {
            if (--self->dispatch_depth_ == 0) {
                self->compact_components();
            }
        }
    } guard(this);

    const std::size_t count = components_.size();
    for (std::size_t i = 0; i < count && i < components_.size(); ++i) {
        if (Component* comp = components_[i].get(); comp && comp->enabled()) {
            comp->on_update(dt);
        }
    }
}

void Entity::draw_components(f32 dt) {
    if (!active_) return;
    struct Guard {
        Entity* self;
        explicit Guard(Entity* s) : self(s) { ++self->dispatch_depth_; }
        ~Guard() {
            if (--self->dispatch_depth_ == 0) {
                self->compact_components();
            }
        }
    } guard(this);

    const std::size_t count = components_.size();
    for (std::size_t i = 0; i < count && i < components_.size(); ++i) {
        if (Component* comp = components_[i].get(); comp && comp->enabled()) {
            comp->on_draw(dt);
        }
    }
}

void Entity::shutdown_components() {
    auto local = std::move(components_);
    components_.clear();
    typed_map_.clear();
    needs_compact_ = false;
    deferred_garbage_.clear();
    for (auto it = local.rbegin(); it != local.rend(); ++it) {
        if (*it) {
            (*it)->on_shutdown();
        }
    }
}

Entity* World::create_entity(const std::string& name, const std::string& tag) {
    auto entity = std::unique_ptr<Entity>(new Entity(next_id_++, name, tag));
    Entity* raw = entity.get();
    entities_.push_back(std::move(entity));
    return raw;
}

Entity* World::find_by_name(const std::string& name) const {
    for (const auto& e : entities_) {
        if (e->name() == name) {
            return e.get();
        }
    }
    return nullptr;
}

Entity* World::find_by_id(u32 id) const {
    for (const auto& e : entities_) {
        if (e->id() == id) {
            return e.get();
        }
    }
    return nullptr;
}

std::vector<Entity*> World::find_by_tag(const std::string& tag) const {
    std::vector<Entity*> out;
    for (const auto& e : entities_) {
        if (e->tag() == tag) {
            out.push_back(e.get());
        }
    }
    return out;
}

void World::destroy_entity(u32 id) {
    pending_destroy_.push_back(id);
}

void World::flush_destroyed() {
    if (pending_destroy_.empty()) {
        return;
    }
    std::vector<u32> batch;
    batch.swap(pending_destroy_);
    for (u32 id : batch) {
        auto it = std::find_if(entities_.begin(), entities_.end(),
                               [id](const std::unique_ptr<Entity>& e) { return e->id() == id; });
        if (it != entities_.end()) {
            std::unique_ptr<Entity> owned = std::move(*it);
            entities_.erase(it);
            owned->shutdown_components();
        }
    }
}

void World::init_all() {
    const std::size_t count = entities_.size();
    for (std::size_t i = 0; i < count && i < entities_.size(); ++i) {
        entities_[i]->init_components();
    }
}

void World::update_all(f32 dt) {
    const std::size_t count = entities_.size();
    for (std::size_t i = 0; i < count && i < entities_.size(); ++i) {
        entities_[i]->update_components(dt);
    }
    flush_destroyed();
}

void World::draw_all(f32 dt) {
    const std::size_t count = entities_.size();
    for (std::size_t i = 0; i < count && i < entities_.size(); ++i) {
        entities_[i]->draw_components(dt);
    }
}

void World::clear() {
    while (!entities_.empty()) {
        auto batch = std::move(entities_);
        entities_.clear();
        pending_destroy_.clear();
        for (auto& e : batch) {
            if (e) {
                e->shutdown_components();
            }
        }
    }
    pending_destroy_.clear();
}

void PrefabRegistry::register_prefab(std::string name, BuilderFn builder) {
    builders_[std::move(name)] = std::move(builder);
}

bool PrefabRegistry::has_prefab(const std::string& name) const {
    return builders_.find(name) != builders_.end();
}

Entity* PrefabRegistry::instantiate(World& world,
                                    const std::string& prefab_name,
                                    const std::string& instance_name,
                                    const std::string& tag) const {
    auto it = builders_.find(prefab_name);
    if (it == builders_.end()) {
        return nullptr;
    }
    const std::string final_name = instance_name.empty() ? prefab_name : instance_name;
    Entity* entity = world.create_entity(final_name, tag);
    it->second(*entity);
    return entity;
}

void PrefabRegistry::clear() {
    builders_.clear();
}

} // namespace tessel

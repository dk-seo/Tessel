#pragma once

#include "tessel/core/collision.hpp"
#include "tessel/core/ecs.hpp"
#include "tessel/core/types.hpp"

#include <string>

namespace tessel {

class AssetManager;
class DeferredRenderer;

class TransformComponent : public Component {
public:
    std::string type_name() const override { return "TransformComponent"; }
    Mat4 world_matrix() const;

    void translate(const Vec3& delta) { position += delta; }
    void rotate_euler(const Vec3& delta_deg) { rotation += delta_deg; }
    void set_position(const Vec3& pos) { position = pos; }
    Vec3 forward() const;

    Vec3 position{0.0f};
    Vec3 scale{1.0f};
    Vec3 rotation{0.0f}; // Euler degrees (YXZ)
};

class MeshRendererComponent : public Component {
public:
    MeshRendererComponent(DeferredRenderer* renderer, AssetManager* assets)
        : renderer_(renderer), assets_(assets) {}

    std::string type_name() const override { return "MeshRendererComponent"; }
    void on_draw(f32 dt) override;

    std::string mesh_name = "Cube";
    std::string material_name = "WallSlate";

private:
    DeferredRenderer* renderer_ = nullptr;
    AssetManager* assets_ = nullptr;
};

class BoxColliderComponent : public Component {
public:
    std::string type_name() const override { return "BoxColliderComponent"; }
    void on_update(f32 dt) override;
    void sync_obb() { on_update(0.0f); }

    AABB local_aabb{Vec3{-0.5f}, Vec3{0.5f}};
    OBB world_obb{};
    std::string tag = "Default";
};

class PointLightComponent : public Component {
public:
    explicit PointLightComponent(DeferredRenderer* renderer) : renderer_(renderer) {}

    std::string type_name() const override { return "PointLightComponent"; }
    void on_draw(f32 dt) override;

    Vec4 color{1.0f, 0.9f, 0.7f, 3.0f}; // rgb + intensity in a
    f32 radius = 22.0f;
    Vec3 offset{0.0f};

private:
    DeferredRenderer* renderer_ = nullptr;
};

void register_engine_components();

} // namespace tessel

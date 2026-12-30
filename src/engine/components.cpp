#include "tessel/engine/components.hpp"
#include "tessel/core/reflection.hpp"
#include "tessel/render/asset_manager.hpp"
#include "tessel/render/deferred_renderer.hpp"

namespace tessel {

Mat4 TransformComponent::world_matrix() const {
    Mat4 m(1.0f);
    m = glm::translate(m, position);
    m = glm::rotate(m, glm::radians(rotation.y), Vec3{0.0f, 1.0f, 0.0f});
    m = glm::rotate(m, glm::radians(rotation.x), Vec3{1.0f, 0.0f, 0.0f});
    m = glm::rotate(m, glm::radians(rotation.z), Vec3{0.0f, 0.0f, 1.0f});
    m = glm::scale(m, scale);
    return m;
}

void MeshRendererComponent::on_draw(f32 /*dt*/) {
    if (!renderer_ || !assets_ || !owner()) return;
    auto* tc = owner()->get_component<TransformComponent>();
    if (!tc) return;

    const Mesh* mesh = assets_->get_mesh(mesh_name);
    const Material& mat = assets_->get_material(material_name);
    renderer_->submit_mesh(tc->world_matrix(), mesh, mat);
}

void BoxColliderComponent::on_update(f32 /*dt*/) {
    if (!owner()) return;
    auto* tc = owner()->get_component<TransformComponent>();
    if (!tc) return;
    world_obb = OBB::from_aabb(local_aabb, tc->world_matrix());
}

void PointLightComponent::on_draw(f32 /*dt*/) {
    if (!renderer_ || !owner()) return;
    auto* tc = owner()->get_component<TransformComponent>();
    if (!tc) return;

    PointLight pl;
    pl.position = tc->position + offset;
    pl.color = color;
    pl.radius = radius;
    renderer_->submit_point_light(pl);
}

void register_engine_components() {
    auto& reg = TypeRegistry::instance();

    if (auto& t = reg.register_type("TransformComponent"); t.fields.empty()) {
        t.fields.push_back(TypeRegistry::make_field("Position", &TransformComponent::position));
        t.fields.push_back(TypeRegistry::make_field("Scale", &TransformComponent::scale));
        t.fields.push_back(TypeRegistry::make_field("Rotation", &TransformComponent::rotation));
    }
    if (auto& t = reg.register_type("MeshRendererComponent"); t.fields.empty()) {
        t.fields.push_back(TypeRegistry::make_field("Mesh", &MeshRendererComponent::mesh_name));
        t.fields.push_back(TypeRegistry::make_field("Material", &MeshRendererComponent::material_name));
    }
    if (auto& t = reg.register_type("BoxColliderComponent"); t.fields.empty()) {
        t.fields.push_back(TypeRegistry::make_field("Tag", &BoxColliderComponent::tag));
    }
    if (auto& t = reg.register_type("PointLightComponent"); t.fields.empty()) {
        t.fields.push_back(TypeRegistry::make_field("Color", &PointLightComponent::color));
        t.fields.push_back(TypeRegistry::make_field("Radius", &PointLightComponent::radius));
        t.fields.push_back(TypeRegistry::make_field("Offset", &PointLightComponent::offset));
    }
}

} // namespace tessel

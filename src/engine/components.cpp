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

Vec3 TransformComponent::forward() const {
    const Mat4 m = world_matrix();
    const Vec3 fwd(-m[2][0], -m[2][1], -m[2][2]);
    const f32 len = glm::length(fwd);
    return (len > 1e-6f) ? (fwd / len) : Vec3{0.0f, 0.0f, -1.0f};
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

    if (auto& t = reg.register_type<Entity>("Entity"); t.fields.empty()) {
        FieldAttributes ro_attr;
        ro_attr.read_only = true;
        ro_attr.serializable = false;
        t.fields.push_back(TypeRegistry::make_property<Entity, u32>(
            "Id",
            [](const Entity& e) { return e.id(); },
            {},
            ro_attr));
        t.fields.push_back(TypeRegistry::make_property<Entity, std::string>(
            "Name",
            [](const Entity& e) { return e.name(); },
            [](Entity& e, const std::string& n) { e.set_name(n); }));
        t.fields.push_back(TypeRegistry::make_property<Entity, std::string>(
            "Tag",
            [](const Entity& e) { return e.tag(); },
            [](Entity& e, const std::string& tag) { e.set_tag(tag); }));
        t.fields.push_back(TypeRegistry::make_property<Entity, bool>(
            "Active",
            [](const Entity& e) { return e.active(); },
            [](Entity& e, const bool& a) { e.set_active(a); }));
    }

    if (auto& t = reg.register_type<TransformComponent>("TransformComponent"); t.fields.empty()) {
        FieldAttributes rot_attr;
        rot_attr.hint = FieldHint::AngleDegrees;
        rot_attr.step = 0.5f;
        rot_attr.tooltip = "Euler rotation in degrees (YXZ order)";

        t.fields.push_back(TypeRegistry::make_field("Position", &TransformComponent::position));
        t.fields.push_back(TypeRegistry::make_field("Scale", &TransformComponent::scale));
        t.fields.push_back(TypeRegistry::make_field("Rotation", &TransformComponent::rotation, rot_attr));

        t.methods.push_back(TypeRegistry::make_method("world_matrix", &TransformComponent::world_matrix));
        t.methods.push_back(TypeRegistry::make_method("translate", &TransformComponent::translate));
        t.methods.push_back(TypeRegistry::make_method("rotate_euler", &TransformComponent::rotate_euler));
        t.methods.push_back(TypeRegistry::make_method("set_position", &TransformComponent::set_position));
        t.methods.push_back(TypeRegistry::make_method("forward", &TransformComponent::forward));

        t.factory = TypeRegistry::make_default_component_factory<TransformComponent>();
    }

    if (auto& t = reg.register_type<MeshRendererComponent>("MeshRendererComponent"); t.fields.empty()) {
        FieldAttributes mesh_attr;
        mesh_attr.hint = FieldHint::AssetPath;
        mesh_attr.tooltip = "Mesh asset name (Cube, Sphere, Cylinder, Torus, Quad)";

        FieldAttributes mat_attr;
        mat_attr.hint = FieldHint::AssetPath;
        mat_attr.tooltip = "Material name from MaterialLibrary";

        t.fields.push_back(TypeRegistry::make_field("Mesh", &MeshRendererComponent::mesh_name, mesh_attr));
        t.fields.push_back(TypeRegistry::make_field("Material", &MeshRendererComponent::material_name, mat_attr));

        t.factory = TypeRegistry::make_component_factory<MeshRendererComponent>(
            [](Entity& e, const ComponentContext& ctx) -> Component* {
                return e.add_component<MeshRendererComponent>(
                    ctx.get<DeferredRenderer>(), ctx.get<AssetManager>());
            });
    }

    if (auto& t = reg.register_type<BoxColliderComponent>("BoxColliderComponent"); t.fields.empty()) {
        t.fields.push_back(TypeRegistry::make_field("Tag", &BoxColliderComponent::tag));
        t.fields.push_back(TypeRegistry::make_property<BoxColliderComponent, Vec3>(
            "LocalMin",
            [](const BoxColliderComponent& c) { return c.local_aabb.min; },
            [](BoxColliderComponent& c, const Vec3& v) { c.local_aabb.min = v; }));
        t.fields.push_back(TypeRegistry::make_property<BoxColliderComponent, Vec3>(
            "LocalMax",
            [](const BoxColliderComponent& c) { return c.local_aabb.max; },
            [](BoxColliderComponent& c, const Vec3& v) { c.local_aabb.max = v; }));

        t.methods.push_back(TypeRegistry::make_method("sync_obb", &BoxColliderComponent::sync_obb));
        t.factory = TypeRegistry::make_default_component_factory<BoxColliderComponent>();
    }

    if (auto& t = reg.register_type<PointLightComponent>("PointLightComponent"); t.fields.empty()) {
        FieldAttributes color_attr;
        color_attr.hint = FieldHint::ColorHDR;
        color_attr.tooltip = "RGB light color with HDR intensity in alpha";

        FieldAttributes radius_attr;
        radius_attr.has_range = true;
        radius_attr.min_val = 0.1f;
        radius_attr.max_val = 200.0f;
        radius_attr.step = 0.25f;

        t.fields.push_back(TypeRegistry::make_field("Color", &PointLightComponent::color, color_attr));
        t.fields.push_back(TypeRegistry::make_field("Radius", &PointLightComponent::radius, radius_attr));
        t.fields.push_back(TypeRegistry::make_field("Offset", &PointLightComponent::offset));

        t.factory = TypeRegistry::make_component_factory<PointLightComponent>(
            [](Entity& e, const ComponentContext& ctx) -> Component* {
                return e.add_component<PointLightComponent>(ctx.get<DeferredRenderer>());
            });
    }
}

} // namespace tessel

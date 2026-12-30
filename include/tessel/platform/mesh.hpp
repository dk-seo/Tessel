#pragma once

#include "tessel/core/collision.hpp"
#include "tessel/core/types.hpp"
#include "tessel/platform/gl.hpp"

#include <string>
#include <vector>

namespace tessel {

struct Vertex {
    Vec3 position{0.0f};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    Vec2 tex_coord{0.0f};
};

struct MeshCpuData {
    std::vector<Vertex> vertices;
    std::vector<u32> indices;
    AABB local_aabb;
};

class Mesh {
public:
    Mesh() = default;
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    static bool load_fbx_cpu(const std::string& path, MeshCpuData& out);
    bool upload(const MeshCpuData& data);
    bool load_fbx(const std::string& path);
    void destroy();

    void draw() const;

    static MeshCpuData build_quad_cpu();
    static MeshCpuData build_cube_cpu();
    static MeshCpuData build_sphere_cpu(u32 stacks = 20, u32 slices = 24);
    static MeshCpuData build_cylinder_cpu(u32 slices = 24);
    static MeshCpuData build_torus_cpu(f32 major_r = 0.5f, f32 minor_r = 0.14f, u32 segs = 32, u32 sides = 16);

    static Mesh create_quad();
    static Mesh create_cube();
    static Mesh create_sphere(u32 stacks = 20, u32 slices = 24);
    static Mesh create_cylinder(u32 slices = 24);
    static Mesh create_torus(f32 major_r = 0.5f, f32 minor_r = 0.14f, u32 segs = 32, u32 sides = 16);

    bool valid() const { return vao_ != 0 && index_count_ > 0; }
    u32 vertex_count() const { return vertex_count_; }
    u32 index_count() const { return index_count_; }
    const AABB& local_aabb() const { return local_aabb_; }

private:
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ebo_ = 0;
    u32 vertex_count_ = 0;
    u32 index_count_ = 0;
    AABB local_aabb_{Vec3{-0.5f}, Vec3{0.5f}};
};

} // namespace tessel

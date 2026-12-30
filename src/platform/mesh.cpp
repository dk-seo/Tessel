#include "tessel/platform/mesh.hpp"

#include "ufbx.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace tessel {

Mesh::~Mesh() {
    destroy();
}

Mesh::Mesh(Mesh&& other) noexcept
    : vao_(other.vao_)
    , vbo_(other.vbo_)
    , ebo_(other.ebo_)
    , vertex_count_(other.vertex_count_)
    , index_count_(other.index_count_)
    , local_aabb_(other.local_aabb_) {
    other.vao_ = other.vbo_ = other.ebo_ = 0;
    other.vertex_count_ = other.index_count_ = 0;
}

Mesh& Mesh::operator=(Mesh&& other) noexcept {
    if (this != &other) {
        destroy();
        vao_ = other.vao_;
        vbo_ = other.vbo_;
        ebo_ = other.ebo_;
        vertex_count_ = other.vertex_count_;
        index_count_ = other.index_count_;
        local_aabb_ = other.local_aabb_;
        other.vao_ = other.vbo_ = other.ebo_ = 0;
        other.vertex_count_ = other.index_count_ = 0;
    }
    return *this;
}

bool Mesh::load_fbx_cpu(const std::string& path, MeshCpuData& out) {
    ufbx_load_opts opts{};
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.target_unit_meters = 1.0f;
    opts.generate_missing_normals = true;

    ufbx_error error;
    ufbx_scene* scene = ufbx_load_file(path.c_str(), &opts, &error);
    if (!scene) {
        log_msg(LogLevel::Warn, "ufbx failed to load " + path + ": " + error.description.data);
        return false;
    }

    out.vertices.clear();
    out.indices.clear();
    Vec3 min_p{std::numeric_limits<f32>::max()};
    Vec3 max_p{-std::numeric_limits<f32>::max()};
    bool any_vertex = false;

    std::vector<uint32_t> tri_indices;

    for (std::size_t mi = 0; mi < scene->meshes.count; ++mi) {
        const ufbx_mesh* mesh = scene->meshes.data[mi];
        if (!mesh || mesh->num_faces == 0) continue;

        ufbx_matrix node_mat = ufbx_identity_matrix;
        if (mesh->instances.count > 0 && mesh->instances.data[0]) {
            node_mat = mesh->instances.data[0]->geometry_to_world;
        }
        const ufbx_matrix normal_mat = ufbx_matrix_for_normals(&node_mat);

        const std::size_t max_tri_idx = mesh->max_face_triangles * 3;
        if (tri_indices.size() < max_tri_idx) {
            tri_indices.resize(max_tri_idx);
        }

        for (std::size_t fi = 0; fi < mesh->faces.count; ++fi) {
            const ufbx_face face = mesh->faces.data[fi];
            const std::size_t num_tris = ufbx_triangulate_face(tri_indices.data(), tri_indices.size(), mesh, face);

            for (std::size_t ti = 0; ti < num_tris * 3; ++ti) {
                const uint32_t corner = tri_indices[ti];
                const ufbx_vec3 raw_pos = ufbx_get_vertex_vec3(&mesh->vertex_position, corner);
                const ufbx_vec3 pos = ufbx_transform_position(&node_mat, raw_pos);

                ufbx_vec3 norm{};
                norm.y = 1.0;
                if (mesh->vertex_normal.exists) {
                    const ufbx_vec3 raw_n = ufbx_get_vertex_vec3(&mesh->vertex_normal, corner);
                    norm = ufbx_transform_direction(&normal_mat, raw_n);
                }

                ufbx_vec2 uv{};
                if (mesh->vertex_uv.exists) {
                    uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, corner);
                }

                Vertex v;
                v.position = Vec3(static_cast<f32>(pos.x), static_cast<f32>(pos.y), static_cast<f32>(pos.z));
                Vec3 n(static_cast<f32>(norm.x), static_cast<f32>(norm.y), static_cast<f32>(norm.z));
                const f32 nlen = glm::length(n);
                v.normal = (nlen > 1e-6f) ? (n / nlen) : Vec3(0.0f, 1.0f, 0.0f);
                v.tex_coord = Vec2(static_cast<f32>(uv.x), static_cast<f32>(uv.y));

                min_p = glm::min(min_p, v.position);
                max_p = glm::max(max_p, v.position);
                any_vertex = true;

                out.indices.push_back(static_cast<u32>(out.vertices.size()));
                out.vertices.push_back(v);
            }
        }
    }

    ufbx_free_scene(scene);

    if (!any_vertex || out.indices.empty()) {
        log_msg(LogLevel::Warn, "ufbx mesh contains no triangles: " + path);
        return false;
    }

    out.local_aabb = AABB{min_p, max_p};
    return true;
}

bool Mesh::upload(const MeshCpuData& data) {
    if (data.vertices.empty() || data.indices.empty()) {
        return false;
    }

    destroy();
    vertex_count_ = static_cast<u32>(data.vertices.size());
    index_count_ = static_cast<u32>(data.indices.size());
    local_aabb_ = data.local_aabb;

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);

    glBindVertexArray(vao_);

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(data.vertices.size() * sizeof(Vertex)),
                 data.vertices.data(),
                 GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(data.indices.size() * sizeof(u32)),
                 data.indices.data(),
                 GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, tex_coord)));

    glBindVertexArray(0);
    return true;
}

bool Mesh::load_fbx(const std::string& path) {
    MeshCpuData cpu;
    if (!load_fbx_cpu(path, cpu)) {
        return false;
    }
    return upload(cpu);
}

void Mesh::destroy() {
    if (ebo_ != 0) { glDeleteBuffers(1, &ebo_); ebo_ = 0; }
    if (vbo_ != 0) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (vao_ != 0) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
    vertex_count_ = 0;
    index_count_ = 0;
}

void Mesh::draw() const {
    if (!valid()) return;
    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(index_count_), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

MeshCpuData Mesh::build_quad_cpu() {
    MeshCpuData data;
    data.vertices = {
        {{-0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}},
        {{ 0.5f, -0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}},
        {{ 0.5f,  0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f}},
        {{-0.5f,  0.5f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f}},
    };
    data.indices = {0, 1, 2, 2, 3, 0};
    data.local_aabb = AABB{{-0.5f, -0.5f, -0.01f}, {0.5f, 0.5f, 0.01f}};
    return data;
}

MeshCpuData Mesh::build_cube_cpu() {
    MeshCpuData data;
    const Vec3 normals[6] = {
        {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}
    };
    const Vec3 corners[6][4] = {
        {{-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}},
        {{ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}},
        {{ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}},
        {{-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}},
        {{-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}},
        {{-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}},
    };
    const Vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

    for (int f = 0; f < 6; ++f) {
        const u32 base = static_cast<u32>(data.vertices.size());
        for (int v = 0; v < 4; ++v) {
            data.vertices.push_back(Vertex{corners[f][v], normals[f], uvs[v]});
        }
        data.indices.push_back(base + 0);
        data.indices.push_back(base + 1);
        data.indices.push_back(base + 2);
        data.indices.push_back(base + 2);
        data.indices.push_back(base + 3);
        data.indices.push_back(base + 0);
    }
    data.local_aabb = AABB{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    return data;
}

MeshCpuData Mesh::build_sphere_cpu(u32 stacks, u32 slices) {
    MeshCpuData data;
    stacks = std::max<u32>(stacks, 2);
    slices = std::max<u32>(slices, 3);
    constexpr f32 PI = 3.14159265359f;

    for (u32 i = 0; i <= stacks; ++i) {
        const f32 v = static_cast<f32>(i) / static_cast<f32>(stacks);
        const f32 phi = v * PI;
        for (u32 j = 0; j <= slices; ++j) {
            const f32 u = static_cast<f32>(j) / static_cast<f32>(slices);
            const f32 theta = u * PI * 2.0f;

            Vec3 n{
                std::sin(phi) * std::cos(theta),
                std::cos(phi),
                std::sin(phi) * std::sin(theta)
            };
            data.vertices.push_back(Vertex{n * 0.5f, n, {u, 1.0f - v}});
        }
    }

    const u32 stride = slices + 1;
    for (u32 i = 0; i < stacks; ++i) {
        for (u32 j = 0; j < slices; ++j) {
            const u32 a = i * stride + j;
            const u32 b = (i + 1) * stride + j;
            const u32 c = (i + 1) * stride + (j + 1);
            const u32 d = i * stride + (j + 1);
            data.indices.push_back(a);
            data.indices.push_back(c);
            data.indices.push_back(b);
            data.indices.push_back(a);
            data.indices.push_back(d);
            data.indices.push_back(c);
        }
    }
    data.local_aabb = AABB{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    return data;
}

MeshCpuData Mesh::build_cylinder_cpu(u32 slices) {
    MeshCpuData data;
    slices = std::max<u32>(slices, 3);
    constexpr f32 PI = 3.14159265359f;
    const f32 r = 0.5f;
    const f32 hy = 0.5f;

    // Side surface
    for (u32 i = 0; i <= slices; ++i) {
        const f32 u = static_cast<f32>(i) / static_cast<f32>(slices);
        const f32 theta = u * PI * 2.0f;
        const f32 cx = std::cos(theta);
        const f32 sz = std::sin(theta);
        const Vec3 n{cx, 0.0f, sz};
        data.vertices.push_back(Vertex{{cx * r, -hy, sz * r}, n, {u, 0.0f}});
        data.vertices.push_back(Vertex{{cx * r,  hy, sz * r}, n, {u, 1.0f}});
    }
    for (u32 i = 0; i < slices; ++i) {
        const u32 a = i * 2;
        const u32 b = a + 1;
        const u32 c = a + 2;
        const u32 d = a + 3;
        data.indices.push_back(a);
        data.indices.push_back(b);
        data.indices.push_back(c);
        data.indices.push_back(b);
        data.indices.push_back(d);
        data.indices.push_back(c);
    }

    // Top cap
    const u32 top_center = static_cast<u32>(data.vertices.size());
    data.vertices.push_back(Vertex{{0.0f, hy, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.5f, 0.5f}});
    for (u32 i = 0; i <= slices; ++i) {
        const f32 theta = static_cast<f32>(i) / static_cast<f32>(slices) * PI * 2.0f;
        const f32 cx = std::cos(theta);
        const f32 sz = std::sin(theta);
        data.vertices.push_back(Vertex{{cx * r, hy, sz * r}, {0.0f, 1.0f, 0.0f}, {cx * 0.5f + 0.5f, sz * 0.5f + 0.5f}});
    }
    for (u32 i = 0; i < slices; ++i) {
        data.indices.push_back(top_center);
        data.indices.push_back(top_center + 1 + i + 1);
        data.indices.push_back(top_center + 1 + i);
    }

    // Bottom cap
    const u32 bot_center = static_cast<u32>(data.vertices.size());
    data.vertices.push_back(Vertex{{0.0f, -hy, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.5f, 0.5f}});
    for (u32 i = 0; i <= slices; ++i) {
        const f32 theta = static_cast<f32>(i) / static_cast<f32>(slices) * PI * 2.0f;
        const f32 cx = std::cos(theta);
        const f32 sz = std::sin(theta);
        data.vertices.push_back(Vertex{{cx * r, -hy, sz * r}, {0.0f, -1.0f, 0.0f}, {cx * 0.5f + 0.5f, sz * 0.5f + 0.5f}});
    }
    for (u32 i = 0; i < slices; ++i) {
        data.indices.push_back(bot_center);
        data.indices.push_back(bot_center + 1 + i);
        data.indices.push_back(bot_center + 1 + i + 1);
    }

    data.local_aabb = AABB{{-r, -hy, -r}, {r, hy, r}};
    return data;
}

MeshCpuData Mesh::build_torus_cpu(f32 major_r, f32 minor_r, u32 segs, u32 sides) {
    MeshCpuData data;
    segs = std::max<u32>(segs, 3);
    sides = std::max<u32>(sides, 3);
    constexpr f32 PI = 3.14159265359f;

    for (u32 i = 0; i <= segs; ++i) {
        const f32 u = static_cast<f32>(i) / static_cast<f32>(segs);
        const f32 theta = u * PI * 2.0f;
        const f32 ct = std::cos(theta);
        const f32 st = std::sin(theta);

        for (u32 j = 0; j <= sides; ++j) {
            const f32 v = static_cast<f32>(j) / static_cast<f32>(sides);
            const f32 phi = v * PI * 2.0f;
            const f32 cp = std::cos(phi);
            const f32 sp = std::sin(phi);

            const f32 r = major_r + minor_r * cp;
            const Vec3 pos{r * ct, minor_r * sp, r * st};
            const Vec3 norm{cp * ct, sp, cp * st};
            data.vertices.push_back(Vertex{pos, glm::normalize(norm), {u, v}});
        }
    }

    const u32 stride = sides + 1;
    for (u32 i = 0; i < segs; ++i) {
        for (u32 j = 0; j < sides; ++j) {
            const u32 a = i * stride + j;
            const u32 b = (i + 1) * stride + j;
            const u32 c = (i + 1) * stride + (j + 1);
            const u32 d = i * stride + (j + 1);
            data.indices.push_back(a);
            data.indices.push_back(c);
            data.indices.push_back(b);
            data.indices.push_back(a);
            data.indices.push_back(d);
            data.indices.push_back(c);
        }
    }
    const f32 ext = major_r + minor_r;
    data.local_aabb = AABB{{-ext, -minor_r, -ext}, {ext, minor_r, ext}};
    return data;
}

Mesh Mesh::create_quad() {
    Mesh m;
    m.upload(build_quad_cpu());
    return m;
}

Mesh Mesh::create_cube() {
    Mesh m;
    m.upload(build_cube_cpu());
    return m;
}

Mesh Mesh::create_sphere(u32 stacks, u32 slices) {
    Mesh m;
    m.upload(build_sphere_cpu(stacks, slices));
    return m;
}

Mesh Mesh::create_cylinder(u32 slices) {
    Mesh m;
    m.upload(build_cylinder_cpu(slices));
    return m;
}

Mesh Mesh::create_torus(f32 major_r, f32 minor_r, u32 segs, u32 sides) {
    Mesh m;
    m.upload(build_torus_cpu(major_r, minor_r, segs, sides));
    return m;
}

} // namespace tessel

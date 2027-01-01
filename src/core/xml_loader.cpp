#include "tessel/core/xml_loader.hpp"
#include "tessel/core/ecs.hpp"

#include <tinyxml2.h>

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace tessel {

namespace {

bool parse_vec2_elem(const tinyxml2::XMLElement* elem, Vec2& out) {
    if (!elem) return false;
    bool found = false;
    for (const auto* f = elem->FirstChildElement("Float32"); f; f = f->NextSiblingElement("Float32")) {
        if (const char* x = f->Attribute("x")) { out.x = std::strtof(x, nullptr); found = true; }
        if (const char* y = f->Attribute("y")) { out.y = std::strtof(y, nullptr); found = true; }
    }
    return found;
}

bool parse_vec3_elem(const tinyxml2::XMLElement* elem, Vec3& out) {
    if (!elem) return false;
    bool found = false;
    for (const auto* f = elem->FirstChildElement("Float32"); f; f = f->NextSiblingElement("Float32")) {
        if (const char* x = f->Attribute("x")) { out.x = std::strtof(x, nullptr); found = true; }
        if (const char* y = f->Attribute("y")) { out.y = std::strtof(y, nullptr); found = true; }
        if (const char* z = f->Attribute("z")) { out.z = std::strtof(z, nullptr); found = true; }
    }
    return found;
}

bool parse_vec4_elem(const tinyxml2::XMLElement* elem, Vec4& out) {
    if (!elem) return false;
    bool found = false;
    for (const auto* f = elem->FirstChildElement("Float32"); f; f = f->NextSiblingElement("Float32")) {
        if (const char* x = f->Attribute("x")) { out.x = std::strtof(x, nullptr); found = true; }
        if (const char* y = f->Attribute("y")) { out.y = std::strtof(y, nullptr); found = true; }
        if (const char* z = f->Attribute("z")) { out.z = std::strtof(z, nullptr); found = true; }
        if (const char* w = f->Attribute("w")) { out.w = std::strtof(w, nullptr); found = true; }
    }
    return found;
}

bool parse_bool_str(const char* s) {
    if (!s) return false;
    return std::strcmp(s, "true") == 0 || std::strcmp(s, "True") == 0 || std::strcmp(s, "1") == 0;
}

std::string trim_key(const char* s) {
    if (!s) return "";
    std::string out(s);
    while (!out.empty() && (out.front() == ' ' || out.front() == '\t')) out.erase(out.begin());
    while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
    return out;
}

void parse_component_params(const tinyxml2::XMLElement* body, ComponentData& comp) {
    if (!body) return;

    // Special-case TransformComponent's 3 unnamed <Vector3f> children:
    // Order in scene XML is: Position, Scale, Rotation
    if (comp.type == "TransformComponent") {
        int vec_idx = 0;
        static const char* names[3] = {"mPosition", "mScale", "mRotation"};
        for (const auto* child = body->FirstChildElement("Vector3f");
             child && vec_idx < 3;
             child = child->NextSiblingElement("Vector3f"), ++vec_idx) {
            Vec3 v{0.0f};
            if (vec_idx == 1) v = Vec3{1.0f};
            parse_vec3_elem(child, v);
            const char* explicit_name = child->Attribute("Name");
            comp.params[explicit_name ? trim_key(explicit_name) : names[vec_idx]] = v;
        }
        return;
    }

    for (const auto* child = body->FirstChildElement(); child; child = child->NextSiblingElement()) {
        const std::string tag = child->Name() ? child->Name() : "";
        if (tag == "Object" || tag == "CharVector") {
            continue;
        }
        if (tag == "Mesh") {
            if (const auto* s = child->FirstChildElement("String")) {
                if (const char* m = s->Attribute("Mesh")) {
                    comp.params["mMesh"] = std::string(m);
                }
            }
        } else if (tag == "Material") {
            if (const auto* s = child->FirstChildElement("String")) {
                if (const char* m = s->Attribute("Material")) {
                    comp.params["mMaterial"] = std::string(m);
                }
            }
        } else if (tag == "Sprite") {
            if (const auto* s = child->FirstChildElement("String")) {
                if (const char* m = s->Attribute("Sprite")) {
                    comp.params["mSprite"] = std::string(m);
                }
            }
        } else if (tag == "Vector2f") {
            Vec2 v{0.0f};
            parse_vec2_elem(child, v);
            const char* vname = child->Attribute("Name");
            comp.params[vname ? trim_key(vname) : tag] = v;
        } else if (tag == "Vector3f") {
            Vec3 v{0.0f};
            parse_vec3_elem(child, v);
            const char* vname = child->Attribute("Name");
            comp.params[vname ? trim_key(vname) : tag] = v;
        } else if (tag == "Vector4f") {
            Vec4 v{0.0f};
            parse_vec4_elem(child, v);
            const char* vname = child->Attribute("Name");
            comp.params[vname ? trim_key(vname) : tag] = v;
        } else if (tag == "Float32" || tag == "float") {
            if (const auto* attr = child->FirstAttribute()) {
                comp.params[trim_key(attr->Name())] = std::strtof(attr->Value(), nullptr);
            }
        } else if (tag == "Float64" || tag == "double") {
            if (const auto* attr = child->FirstAttribute()) {
                comp.params[trim_key(attr->Name())] = std::strtod(attr->Value(), nullptr);
            }
        } else if (tag == "Int32" || tag == "int") {
            if (const auto* attr = child->FirstAttribute()) {
                const std::string raw = trim_key(attr->Value());
                char* endp = nullptr;
                errno = 0;
                const long long parsed = std::strtoll(raw.c_str(), &endp, 10);
                if (errno == 0 && endp && endp != raw.c_str() && *endp == '\0' &&
                    parsed >= static_cast<long long>(std::numeric_limits<i32>::min()) &&
                    parsed <= static_cast<long long>(std::numeric_limits<i32>::max())) {
                    comp.params[trim_key(attr->Name())] = static_cast<i32>(parsed);
                }
            }
        } else if (tag == "UInt32" || tag == "uint") {
            if (const auto* attr = child->FirstAttribute()) {
                const std::string raw = trim_key(attr->Value());
                if (!raw.empty() && raw.front() != '-') {
                    char* endp = nullptr;
                    errno = 0;
                    const unsigned long long parsed = std::strtoull(raw.c_str(), &endp, 10);
                    if (errno == 0 && endp && endp != raw.c_str() && *endp == '\0' &&
                        parsed <= static_cast<unsigned long long>(std::numeric_limits<u32>::max())) {
                        comp.params[trim_key(attr->Name())] = static_cast<u32>(parsed);
                    }
                }
            }
        } else if (tag == "Boolean" || tag == "bool") {
            if (const auto* attr = child->FirstAttribute()) {
                comp.params[trim_key(attr->Name())] = parse_bool_str(attr->Value());
            }
        } else if (tag == "String") {
            if (const auto* attr = child->FirstAttribute()) {
                comp.params[trim_key(attr->Name())] = std::string(attr->Value());
            }
        }
    }
}

bool field_value_to_xml(const FieldInfo& field, const FieldValue& val, XmlParamValue& out) {
    if (field.type == FieldType::Enum) {
        if (const auto* i = std::get_if<i32>(&val)) {
            if (const auto* e = TypeRegistry::instance().find_enum(field.attrs.enum_type)) {
                if (const std::string* ename = e->name_of(*i)) {
                    out = *ename;
                    return true;
                }
            }
            out = *i;
            return true;
        }
        return false;
    }

    if (const auto* b = std::get_if<bool>(&val)) { out = *b; return true; }
    if (const auto* i = std::get_if<i32>(&val)) { out = *i; return true; }
    if (const auto* u = std::get_if<u32>(&val)) { out = *u; return true; }
    if (const auto* f = std::get_if<f32>(&val)) { out = *f; return true; }
    if (const auto* d = std::get_if<f64>(&val)) { out = *d; return true; }
    if (const auto* s = std::get_if<std::string>(&val)) { out = *s; return true; }
    if (const auto* v2 = std::get_if<Vec2>(&val)) { out = *v2; return true; }
    if (const auto* v3 = std::get_if<Vec3>(&val)) { out = *v3; return true; }
    if (const auto* v4 = std::get_if<Vec4>(&val)) { out = *v4; return true; }
    if (const auto* eid = std::get_if<EntityId>(&val)) { out = eid->value; return true; }
    if (const auto* sid = std::get_if<StringId>(&val)) {
        out = StringInterner::instance().resolve(*sid);
        return true;
    }
    return false;
}

bool xml_to_field_value(const FieldInfo& field, const XmlParamValue& param, FieldValue& out) {
    if (field.type == FieldType::Enum) {
        if (const auto* s = std::get_if<std::string>(&param)) {
            if (const auto* e = TypeRegistry::instance().find_enum(field.attrs.enum_type)) {
                if (auto val = e->value_of(*s)) {
                    out = *val;
                    return true;
                }
            }
            return false;
        }
        if (const auto* i = std::get_if<i32>(&param)) { out = *i; return true; }
        return false;
    }

    if (field.type == FieldType::EntityId) {
        if (const auto* u = std::get_if<u32>(&param)) { out = EntityId{*u}; return true; }
        if (const auto* i = std::get_if<i32>(&param); i && *i >= 0) {
            out = EntityId{static_cast<u32>(*i)};
            return true;
        }
        return false;
    }

    if (field.type == FieldType::StringId) {
        if (const auto* s = std::get_if<std::string>(&param)) { out = StringId(*s); return true; }
        return false;
    }

    if (const auto* b = std::get_if<bool>(&param)) { out = *b; return true; }
    if (const auto* i = std::get_if<i32>(&param)) { out = *i; return true; }
    if (const auto* u = std::get_if<u32>(&param)) { out = *u; return true; }
    if (const auto* f = std::get_if<f32>(&param)) { out = *f; return true; }
    if (const auto* d = std::get_if<f64>(&param)) { out = *d; return true; }
    if (const auto* s = std::get_if<std::string>(&param)) { out = *s; return true; }
    if (const auto* v2 = std::get_if<Vec2>(&param)) { out = *v2; return true; }
    if (const auto* v3 = std::get_if<Vec3>(&param)) { out = *v3; return true; }
    if (const auto* v4 = std::get_if<Vec4>(&param)) { out = *v4; return true; }
    return false;
}

} // namespace

f32 ComponentData::get_float(const std::string& key, f32 fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<f32>(&it->second)) return *v;
    if (const auto* dv = std::get_if<f64>(&it->second)) return static_cast<f32>(*dv);
    if (const auto* iv = std::get_if<i32>(&it->second)) return static_cast<f32>(*iv);
    if (const auto* uv = std::get_if<u32>(&it->second)) return static_cast<f32>(*uv);
    return fallback;
}

f64 ComponentData::get_double(const std::string& key, f64 fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* dv = std::get_if<f64>(&it->second)) return *dv;
    if (const auto* v = std::get_if<f32>(&it->second)) return static_cast<f64>(*v);
    if (const auto* iv = std::get_if<i32>(&it->second)) return static_cast<f64>(*iv);
    if (const auto* uv = std::get_if<u32>(&it->second)) return static_cast<f64>(*uv);
    return fallback;
}

i32 ComponentData::get_int(const std::string& key, i32 fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<i32>(&it->second)) return *v;
    if (const auto* uv = std::get_if<u32>(&it->second)) {
        if (*uv <= static_cast<u32>(std::numeric_limits<i32>::max())) return static_cast<i32>(*uv);
        return fallback;
    }
    if (const auto* fv = std::get_if<f32>(&it->second)) {
        if (std::isfinite(*fv) && *fv >= static_cast<f32>(std::numeric_limits<i32>::min()) && *fv < 2147483648.0f) {
            return static_cast<i32>(*fv);
        }
        return fallback;
    }
    if (const auto* dv = std::get_if<f64>(&it->second)) {
        if (std::isfinite(*dv) && *dv >= static_cast<f64>(std::numeric_limits<i32>::min()) &&
            *dv <= static_cast<f64>(std::numeric_limits<i32>::max())) {
            return static_cast<i32>(*dv);
        }
        return fallback;
    }
    return fallback;
}

u32 ComponentData::get_uint(const std::string& key, u32 fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* uv = std::get_if<u32>(&it->second)) return *uv;
    if (const auto* iv = std::get_if<i32>(&it->second); iv && *iv >= 0) return static_cast<u32>(*iv);
    if (const auto* fv = std::get_if<f32>(&it->second)) {
        if (std::isfinite(*fv) && *fv >= 0.0f && *fv < 4294967296.0f) {
            return static_cast<u32>(*fv);
        }
        return fallback;
    }
    if (const auto* dv = std::get_if<f64>(&it->second)) {
        if (std::isfinite(*dv) && *dv >= 0.0 && *dv <= static_cast<f64>(std::numeric_limits<u32>::max())) {
            return static_cast<u32>(*dv);
        }
        return fallback;
    }
    return fallback;
}

bool ComponentData::get_bool(const std::string& key, bool fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<bool>(&it->second)) return *v;
    return fallback;
}

std::string ComponentData::get_string(const std::string& key, const std::string& fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<std::string>(&it->second)) return *v;
    return fallback;
}

Vec2 ComponentData::get_vec2(const std::string& key, const Vec2& fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<Vec2>(&it->second)) return *v;
    return fallback;
}

Vec3 ComponentData::get_vec3(const std::string& key, const Vec3& fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<Vec3>(&it->second)) return *v;
    return fallback;
}

Vec4 ComponentData::get_vec4(const std::string& key, const Vec4& fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<Vec4>(&it->second)) return *v;
    return fallback;
}

namespace xml_loader {

std::vector<MaterialData> load_materials(const std::string& filepath) {
    std::vector<MaterialData> materials;
    tinyxml2::XMLDocument doc;
    if (doc.LoadFile(filepath.c_str()) != tinyxml2::XML_SUCCESS) {
        log_msg(LogLevel::Warn, "Failed to load materials XML: " + filepath);
        return materials;
    }

    for (const auto* elem = doc.FirstChildElement("Phong"); elem; elem = elem->NextSiblingElement("Phong")) {
        MaterialData mat;
        for (const auto* child = elem->FirstChildElement(); child; child = child->NextSiblingElement()) {
            const std::string tag = child->Name() ? child->Name() : "";
            if (tag == "String") {
                if (const char* n = child->Attribute("Name")) {
                    mat.name = n;
                } else if (const char* t = child->Attribute("Texture")) {
                    mat.texture_name = t;
                }
            } else if (tag == "Vector3f") {
                parse_vec3_elem(child, mat.specular);
            } else if (tag == "Float32") {
                if (const char* r = child->Attribute("Roughness")) {
                    mat.roughness = std::strtof(r, nullptr);
                }
            }
        }
        if (!mat.name.empty()) {
            materials.push_back(std::move(mat));
        }
    }

    return materials;
}

SceneData load_scene_xml(const std::string& filepath) {
    SceneData scene;
    scene.source_path = filepath;

    tinyxml2::XMLDocument doc;
    if (doc.LoadFile(filepath.c_str()) != tinyxml2::XML_SUCCESS) {
        log_msg(LogLevel::Warn, "Failed to load scene XML: " + filepath);
        return scene;
    }

    for (const auto* obj = doc.FirstChildElement("Object"); obj; obj = obj->NextSiblingElement("Object")) {
        EntityData entity;
        for (const auto* hash = obj->FirstChildElement("Hash"); hash; hash = hash->NextSiblingElement("Hash")) {
            if (const char* t = hash->Attribute("Type")) {
                entity.type_tag = t;
            }
            if (const char* n = hash->Attribute("Name")) {
                entity.name = n;
            }
        }

        if (const auto* comp_vec = obj->FirstChildElement("ObjectComponentVector")) {
            for (const auto* sc = comp_vec->FirstChildElement("ScriptComponent");
                 sc;
                 sc = sc->NextSiblingElement("ScriptComponent")) {
                ComponentData comp;
                if (const auto* st = sc->FirstChildElement("ScriptType")) {
                    if (const auto* s = st->FirstChildElement("String")) {
                        if (const char* t = s->Attribute("Type")) {
                            comp.type = t;
                        }
                    }
                }
                if (!comp.type.empty()) {
                    const auto* body = sc->FirstChildElement(comp.type.c_str());
                    parse_component_params(body, comp);
                    entity.components.push_back(std::move(comp));
                }
            }
        }

        if (!entity.name.empty() || !entity.components.empty()) {
            scene.entities.push_back(std::move(entity));
        }
    }

    return scene;
}

bool save_scene_xml(const std::string& filepath, const SceneData& scene) {
    tinyxml2::XMLDocument doc;
    for (const auto& entity : scene.entities) {
        auto* obj = doc.NewElement("Object");
        auto* hash_type = doc.NewElement("Hash");
        hash_type->SetAttribute("Type", entity.type_tag.c_str());
        obj->InsertEndChild(hash_type);

        auto* hash_name = doc.NewElement("Hash");
        hash_name->SetAttribute("Name", entity.name.c_str());
        obj->InsertEndChild(hash_name);

        auto* vec = doc.NewElement("ObjectComponentVector");
        vec->SetAttribute("Size", static_cast<int>(entity.components.size()));

        for (const auto& comp : entity.components) {
            auto* sc = doc.NewElement("ScriptComponent");
            auto* st = doc.NewElement("ScriptType");
            auto* s = doc.NewElement("String");
            s->SetAttribute("Type", comp.type.c_str());
            st->InsertEndChild(s);
            sc->InsertEndChild(st);

            auto* body = doc.NewElement(comp.type.c_str());
            if (comp.type == "TransformComponent") {
                const bool uses_reflected_names =
                    comp.params.find("Position") != comp.params.end() ||
                    comp.params.find("Scale") != comp.params.end() ||
                    comp.params.find("Rotation") != comp.params.end();

                const char* legacy_names[3] = {"mPosition", "mScale", "mRotation"};
                const char* reflected_names[3] = {"Position", "Scale", "Rotation"};
                for (int idx = 0; idx < 3; ++idx) {
                    const Vec3 fallback = (idx == 1) ? Vec3{1.0f} : Vec3{0.0f};
                    const char* primary = uses_reflected_names ? reflected_names[idx] : legacy_names[idx];
                    const char* secondary = uses_reflected_names ? legacy_names[idx] : reflected_names[idx];
                    const Vec3 v = (comp.params.find(primary) != comp.params.end())
                        ? comp.get_vec3(primary, fallback)
                        : comp.get_vec3(secondary, fallback);
                    auto* bv = doc.NewElement("Vector3f");
                    if (uses_reflected_names) {
                        bv->SetAttribute("Name", reflected_names[idx]);
                    }
                    auto* fx = doc.NewElement("Float32"); fx->SetAttribute("x", v.x); bv->InsertEndChild(fx);
                    auto* fy = doc.NewElement("Float32"); fy->SetAttribute("y", v.y); bv->InsertEndChild(fy);
                    auto* fz = doc.NewElement("Float32"); fz->SetAttribute("z", v.z); bv->InsertEndChild(fz);
                    body->InsertEndChild(bv);
                }
            } else {
                for (const auto& [k, val] : comp.params) {
                    if (const auto* f = std::get_if<f32>(&val)) {
                        auto* e = doc.NewElement("Float32"); e->SetAttribute(k.c_str(), *f); body->InsertEndChild(e);
                    } else if (const auto* d = std::get_if<f64>(&val)) {
                        auto* e = doc.NewElement("Float64"); e->SetAttribute(k.c_str(), *d); body->InsertEndChild(e);
                    } else if (const auto* i = std::get_if<i32>(&val)) {
                        auto* e = doc.NewElement("Int32"); e->SetAttribute(k.c_str(), *i); body->InsertEndChild(e);
                    } else if (const auto* u = std::get_if<u32>(&val)) {
                        auto* e = doc.NewElement("UInt32"); e->SetAttribute(k.c_str(), *u); body->InsertEndChild(e);
                    } else if (const auto* b = std::get_if<bool>(&val)) {
                        auto* e = doc.NewElement("Boolean"); e->SetAttribute(k.c_str(), *b ? "true" : "false"); body->InsertEndChild(e);
                    } else if (const auto* str = std::get_if<std::string>(&val)) {
                        if (k == "mMesh") {
                            auto* m = doc.NewElement("Mesh");
                            auto* se = doc.NewElement("String"); se->SetAttribute("Mesh", str->c_str());
                            m->InsertEndChild(se); body->InsertEndChild(m);
                        } else if (k == "mMaterial") {
                            auto* m = doc.NewElement("Material");
                            auto* se = doc.NewElement("String"); se->SetAttribute("Material", str->c_str());
                            m->InsertEndChild(se); body->InsertEndChild(m);
                        } else if (k == "mSprite") {
                            auto* m = doc.NewElement("Sprite");
                            auto* se = doc.NewElement("String"); se->SetAttribute("Sprite", str->c_str());
                            m->InsertEndChild(se); body->InsertEndChild(m);
                        } else {
                            auto* e = doc.NewElement("String"); e->SetAttribute(k.c_str(), str->c_str()); body->InsertEndChild(e);
                        }
                    } else if (const auto* v2 = std::get_if<Vec2>(&val)) {
                        auto* bv = doc.NewElement("Vector2f");
                        bv->SetAttribute("Name", k.c_str());
                        auto* fx = doc.NewElement("Float32"); fx->SetAttribute("x", v2->x); bv->InsertEndChild(fx);
                        auto* fy = doc.NewElement("Float32"); fy->SetAttribute("y", v2->y); bv->InsertEndChild(fy);
                        body->InsertEndChild(bv);
                    } else if (const auto* v3 = std::get_if<Vec3>(&val)) {
                        auto* bv = doc.NewElement("Vector3f");
                        bv->SetAttribute("Name", k.c_str());
                        auto* fx = doc.NewElement("Float32"); fx->SetAttribute("x", v3->x); bv->InsertEndChild(fx);
                        auto* fy = doc.NewElement("Float32"); fy->SetAttribute("y", v3->y); bv->InsertEndChild(fy);
                        auto* fz = doc.NewElement("Float32"); fz->SetAttribute("z", v3->z); bv->InsertEndChild(fz);
                        body->InsertEndChild(bv);
                    } else if (const auto* v4 = std::get_if<Vec4>(&val)) {
                        auto* bv = doc.NewElement("Vector4f");
                        bv->SetAttribute("Name", k.c_str());
                        auto* fx = doc.NewElement("Float32"); fx->SetAttribute("x", v4->x); bv->InsertEndChild(fx);
                        auto* fy = doc.NewElement("Float32"); fy->SetAttribute("y", v4->y); bv->InsertEndChild(fy);
                        auto* fz = doc.NewElement("Float32"); fz->SetAttribute("z", v4->z); bv->InsertEndChild(fz);
                        auto* fw = doc.NewElement("Float32"); fw->SetAttribute("w", v4->w); bv->InsertEndChild(fw);
                        body->InsertEndChild(bv);
                    }
                }
            }
            sc->InsertEndChild(body);
            vec->InsertEndChild(sc);
        }

        obj->InsertEndChild(vec);
        doc.InsertEndChild(obj);
    }

    return doc.SaveFile(filepath.c_str()) == tinyxml2::XML_SUCCESS;
}

SceneData serialize_world(const World& world) {
    SceneData scene;
    const auto& registry = TypeRegistry::instance();

    for (const auto& entity : world.entities()) {
        EntityData ed;
        ed.name = entity->name();
        ed.type_tag = entity->tag();

        for (const auto& comp : entity->components()) {
            const std::string cname = comp->type_name();
            const TypeInfo* info = registry.find_type(cname);
            if (!info) continue;

            ComponentData cd;
            cd.type = cname;
            for (const auto& field : info->fields) {
                if (!field.attrs.serializable) continue;
                const FieldValue val = field.getter(comp.get());
                XmlParamValue xval;
                if (field_value_to_xml(field, val, xval)) {
                    cd.params[field.name] = std::move(xval);
                }
            }
            ed.components.push_back(std::move(cd));
        }
        scene.entities.push_back(std::move(ed));
    }

    return scene;
}

void deserialize_world(const SceneData& scene, World& world, const ComponentContext& ctx) {
    const auto& registry = TypeRegistry::instance();

    for (const auto& ed : scene.entities) {
        Entity* entity = world.create_entity(ed.name, ed.type_tag);
        for (const auto& cd : ed.components) {
            const TypeInfo* info = registry.find_type(cd.type);
            if (!info || !info->factory.is_valid()) {
                log_msg(LogLevel::Warn, "Cannot deserialize unregistered component type: " + cd.type);
                continue;
            }
            Component* comp = info->factory.add_to_entity(*entity, ctx);
            if (!comp) continue;

            for (const auto& [param_name, param_val] : cd.params) {
                std::string lookup_name = param_name;
                if (cd.type == "TransformComponent") {
                    if (param_name == "mPosition") lookup_name = "Position";
                    else if (param_name == "mScale") lookup_name = "Scale";
                    else if (param_name == "mRotation") lookup_name = "Rotation";
                }
                const FieldInfo* field = info->find_field(lookup_name);
                if (!field || field->attrs.read_only) continue;

                FieldValue fval;
                if (xml_to_field_value(*field, param_val, fval)) {
                    field->setter(comp, fval);
                }
            }
        }
    }
}

} // namespace xml_loader

} // namespace tessel

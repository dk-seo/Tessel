#include "tessel/core/xml_loader.hpp"

#include <tinyxml2.h>

#include <cmath>
#include <cstdlib>
#include <limits>
#include <cstring>

namespace tessel {

namespace {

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
            comp.params[names[vec_idx]] = v;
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
        } else if (tag == "Vector3f") {
            Vec3 v{0.0f};
            parse_vec3_elem(child, v);
            const char* vname = child->Attribute("Name");
            comp.params[vname ? trim_key(vname) : tag] = v;
        } else if (tag == "Float32" || tag == "float") {
            if (const auto* attr = child->FirstAttribute()) {
                comp.params[trim_key(attr->Name())] = std::strtof(attr->Value(), nullptr);
            }
        } else if (tag == "Int32" || tag == "int") {
            if (const auto* attr = child->FirstAttribute()) {
                comp.params[trim_key(attr->Name())] = static_cast<i32>(std::strtol(attr->Value(), nullptr, 10));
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

} // namespace

f32 ComponentData::get_float(const std::string& key, f32 fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<f32>(&it->second)) return *v;
    if (const auto* iv = std::get_if<i32>(&it->second)) return static_cast<f32>(*iv);
    return fallback;
}

i32 ComponentData::get_int(const std::string& key, i32 fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<i32>(&it->second)) return *v;
    if (const auto* fv = std::get_if<f32>(&it->second)) {
        if (std::isfinite(*fv) && *fv >= static_cast<f32>(std::numeric_limits<i32>::min()) && *fv < 2147483648.0f) {
            return static_cast<i32>(*fv);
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

Vec3 ComponentData::get_vec3(const std::string& key, const Vec3& fallback) const {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    if (const auto* v = std::get_if<Vec3>(&it->second)) return *v;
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
                const char* names[3] = {"mPosition", "mScale", "mRotation"};
                for (const char* k : names) {
                    const Vec3 v = comp.get_vec3(k, std::strcmp(k, "mScale") == 0 ? Vec3{1.0f} : Vec3{0.0f});
                    auto* bv = doc.NewElement("Vector3f");
                    auto* fx = doc.NewElement("Float32"); fx->SetAttribute("x", v.x); bv->InsertEndChild(fx);
                    auto* fy = doc.NewElement("Float32"); fy->SetAttribute("y", v.y); bv->InsertEndChild(fy);
                    auto* fz = doc.NewElement("Float32"); fz->SetAttribute("z", v.z); bv->InsertEndChild(fz);
                    body->InsertEndChild(bv);
                }
            } else {
                for (const auto& [k, val] : comp.params) {
                    if (const auto* f = std::get_if<f32>(&val)) {
                        auto* e = doc.NewElement("Float32"); e->SetAttribute(k.c_str(), *f); body->InsertEndChild(e);
                    } else if (const auto* i = std::get_if<i32>(&val)) {
                        auto* e = doc.NewElement("Int32"); e->SetAttribute(k.c_str(), *i); body->InsertEndChild(e);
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
                    } else if (const auto* v3 = std::get_if<Vec3>(&val)) {
                        auto* bv = doc.NewElement("Vector3f");
                        bv->SetAttribute("Name", k.c_str());
                        auto* fx = doc.NewElement("Float32"); fx->SetAttribute("x", v3->x); bv->InsertEndChild(fx);
                        auto* fy = doc.NewElement("Float32"); fy->SetAttribute("y", v3->y); bv->InsertEndChild(fy);
                        auto* fz = doc.NewElement("Float32"); fz->SetAttribute("z", v3->z); bv->InsertEndChild(fz);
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

} // namespace xml_loader

} // namespace tessel

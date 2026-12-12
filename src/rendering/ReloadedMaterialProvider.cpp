#include "ReloadedMaterialProvider.hpp"

#include <godot_cpp/core/class_db.hpp>

namespace godot {
    void ReloadedMaterialProvider::_bind_methods() {
        ClassDB::bind_method(D_METHOD("set_weathered", "weathered"), &ReloadedMaterialProvider::set_weathered);
        ClassDB::bind_method(D_METHOD("get_weathered"), &ReloadedMaterialProvider::get_weathered);
        ADD_PROPERTY(PropertyInfo(Variant::BOOL, "weathered"), "set_weathered", "get_weathered");
        ClassDB::bind_method(D_METHOD("material_get", "path", "options"), &ReloadedMaterialProvider::material_get);
        ClassDB::bind_method(
                D_METHOD("material_get_texture_size", "path"), &ReloadedMaterialProvider::material_get_texture_size);
        ClassDB::bind_method(
                D_METHOD("material_get_texture_length", "path"),
                &ReloadedMaterialProvider::material_get_texture_length);
        GDVIRTUAL_BIND(_material_get, "path", "options");
        GDVIRTUAL_BIND(_material_get_texture_size, "path");
        GDVIRTUAL_BIND(_material_get_texture_length, "path");
    }

    void ReloadedMaterialProvider::set_weathered(const bool p_weathered) {
        weathered = p_weathered;
    }

    bool ReloadedMaterialProvider::get_weathered() const {
        return weathered;
    }

    Ref<Material> ReloadedMaterialProvider::material_get(const String &p_path, const Dictionary &p_options) const {
        Ref<Material> material;
        GDVIRTUAL_CALL(_material_get, p_path, p_options, material);
        return material;
    }

    Vector2i ReloadedMaterialProvider::material_get_texture_size(const String &p_path) const {
        Vector2i size;
        GDVIRTUAL_CALL(_material_get_texture_size, p_path, size);
        return size;
    }

    double ReloadedMaterialProvider::material_get_texture_length(const String &p_path) const {
        double length = -1.0;
        GDVIRTUAL_CALL(_material_get_texture_length, p_path, length);
        return length;
    }
} // namespace godot

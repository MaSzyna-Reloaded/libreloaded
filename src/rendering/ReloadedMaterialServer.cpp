#include "ReloadedMaterialServer.hpp"

#include <godot_cpp/core/class_db.hpp>

namespace godot {
    ReloadedMaterialServer *ReloadedMaterialServer::singleton = nullptr;

    ReloadedMaterialServer *ReloadedMaterialServer::get_instance() {
        return singleton;
    }

    ReloadedMaterialServer::ReloadedMaterialServer() {
        singleton = this;
    }

    ReloadedMaterialServer::~ReloadedMaterialServer() {
        singleton = nullptr;
    }

    void ReloadedMaterialServer::_bind_methods() {
        ClassDB::bind_method(
                D_METHOD("provider_register", "name", "provider_id"), &ReloadedMaterialServer::provider_register);
        ClassDB::bind_method(
                D_METHOD("provider_unregister", "name", "provider_id"), &ReloadedMaterialServer::provider_unregister);
        ClassDB::bind_method(D_METHOD("provider_get", "name"), &ReloadedMaterialServer::provider_get);
        ClassDB::bind_method(D_METHOD("provider_get_list"), &ReloadedMaterialServer::provider_get_list);
        ClassDB::bind_method(
                D_METHOD("material_get", "uri", "options"), &ReloadedMaterialServer::material_get,
                DEFVAL(Dictionary()));
        ClassDB::bind_method(
                D_METHOD("material_get_weathered", "uri"), &ReloadedMaterialServer::material_get_weathered);
        ClassDB::bind_method(
                D_METHOD("material_get_texture_size", "uri"), &ReloadedMaterialServer::material_get_texture_size);
        ClassDB::bind_method(
                D_METHOD("material_get_texture_length", "uri"), &ReloadedMaterialServer::material_get_texture_length);

        BIND_ENUM_CONSTANT(OPTION_CULL_DISABLED);
    }

    void ReloadedMaterialServer::provider_register(const StringName &p_name, const uint64_t p_provider_id) {
        providers.provider_register(p_name, p_provider_id);
    }

    void ReloadedMaterialServer::provider_unregister(const StringName &p_name, const uint64_t p_provider_id) {
        providers.provider_unregister(p_name, p_provider_id);
    }

    uint64_t ReloadedMaterialServer::provider_get(const StringName &p_name) const {
        return providers.provider_get(p_name);
    }

    PackedStringArray ReloadedMaterialServer::provider_get_list() const {
        return providers.provider_get_list();
    }

    Ref<ReloadedMaterialProvider> ReloadedMaterialServer::_get_provider(const String &p_uri, String &p_path) const {
        return Ref<ReloadedMaterialProvider>(
                Object::cast_to<ReloadedMaterialProvider>(providers.provider_resolve(p_uri, p_path)));
    }

    Ref<Material> ReloadedMaterialServer::material_get(const String &p_uri, const Dictionary &p_options) const {
        String path;
        const Ref<ReloadedMaterialProvider> provider = _get_provider(p_uri, path);
        return provider.is_valid() ? provider->material_get(path, p_options) : Ref<Material>();
    }

    bool ReloadedMaterialServer::material_get_weathered(const String &p_uri) const {
        String path;
        const Ref<ReloadedMaterialProvider> provider = _get_provider(p_uri, path);
        return provider.is_valid() && provider->get_weathered();
    }

    Vector2i ReloadedMaterialServer::material_get_texture_size(const String &p_uri) const {
        String path;
        const Ref<ReloadedMaterialProvider> provider = _get_provider(p_uri, path);
        return provider.is_valid() ? provider->material_get_texture_size(path) : Vector2i();
    }

    double ReloadedMaterialServer::material_get_texture_length(const String &p_uri) const {
        String path;
        const Ref<ReloadedMaterialProvider> provider = _get_provider(p_uri, path);
        return provider.is_valid() ? provider->material_get_texture_length(path) : -1.0;
    }
} // namespace godot

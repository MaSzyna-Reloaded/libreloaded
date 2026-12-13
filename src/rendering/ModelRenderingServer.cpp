#include "rendering/ModelRenderingBackend.hpp"
#include "rendering/ModelRenderingServer.hpp"
#include "scenery/SceneryStreamingProvider.hpp"
#include "scenery/SceneryStreamingServer.hpp"
#include "simulation/SimulationServer.hpp"
#include "utils/ReloadedProjectSetting.hpp"
#include "utils/Units.hpp"
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/templates/local_vector.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
    const char *ModelRenderingServer::instance_built_signal = "instance_built";
    const char *ModelRenderingServer::instance_cleared_signal = "instance_cleared";
    const char *ModelRenderingServer::instance_freed_signal = "instance_freed";
    const char *ModelRenderingServer::instance_channels_changed_signal = "instance_channels_changed";
    ModelRenderingServer *ModelRenderingServer::singleton = nullptr;

    void ModelRenderingServer::project_settings_register() {
        ReloadedProjectSetting::add(BACKEND_SETTING, StringName(), Variant::STRING_NAME);
        ReloadedProjectSetting::add(
                BODY_LAYER_SETTING, DEFAULT_BODY_LAYER, Variant::INT, PROPERTY_HINT_LAYERS_3D_PHYSICS);
        ReloadedProjectSetting::add(
                INTERIOR_LAYER_SETTING, DEFAULT_INTERIOR_LAYER, Variant::INT, PROPERTY_HINT_LAYERS_3D_PHYSICS);
    }

    void ModelRenderingServer::_bind_methods() {
        ClassDB::bind_method(
                D_METHOD("backend_register", "name", "backend_id"), &ModelRenderingServer::backend_register);
        ClassDB::bind_method(
                D_METHOD("backend_unregister", "name", "backend_id"), &ModelRenderingServer::backend_unregister);
        ClassDB::bind_method(D_METHOD("backend_get", "name"), &ModelRenderingServer::backend_get);
        ClassDB::bind_method(D_METHOD("backend_get_list"), &ModelRenderingServer::backend_get_list);
        ClassDB::bind_method(D_METHOD("light_get_list"), &ModelRenderingServer::light_get_list);
        ClassDB::bind_method(D_METHOD("model_load", "provider", "name"), &ModelRenderingServer::model_load);
        ClassDB::bind_method(D_METHOD("model_load_uri", "uri"), &ModelRenderingServer::model_load_uri);
        ClassDB::bind_method(
                D_METHOD("material_preload", "provider", "model", "data_path", "skins", "max_texture_size"),
                &ModelRenderingServer::material_preload);
        ClassDB::bind_method(
                D_METHOD("instance_create", "provider", "model", "instancer", "instance_kind"),
                &ModelRenderingServer::instance_create);
        ClassDB::bind_method(
                D_METHOD(
                        "instance_register", "provider", "name", "skins", "transform", "range_begin", "range_end",
                        "scenario"),
                &ModelRenderingServer::instance_register);
        ClassDB::bind_method(
                D_METHOD("instance_register_uri", "uri", "skins", "transform", "range_begin", "range_end", "scenario"),
                &ModelRenderingServer::instance_register_uri);
        ClassDB::bind_method(D_METHOD("instance_free", "instance"), &ModelRenderingServer::instance_free);
        ClassDB::bind_method(D_METHOD("instance_build", "instance"), &ModelRenderingServer::instance_build);
        ClassDB::bind_method(
                D_METHOD(
                        "instance_set_options", "instance", "data_path", "skins", "exclude_node_names", "force_alpha",
                        "force_alpha_part_paths", "max_texture_size", "low_poly_interior"),
                &ModelRenderingServer::instance_set_options, DEFVAL(false));
        ClassDB::bind_method(
                D_METHOD("instance_set_scenario", "instance", "scenario"),
                &ModelRenderingServer::instance_set_scenario);
        ClassDB::bind_method(
                D_METHOD("instance_set_transform", "instance", "transform"),
                &ModelRenderingServer::instance_set_transform);
        ClassDB::bind_method(
                D_METHOD("instance_set_visible", "instance", "visible"), &ModelRenderingServer::instance_set_visible);
        ClassDB::bind_method(
                D_METHOD("instance_attach_object_instance_id", "instance", "id"),
                &ModelRenderingServer::instance_attach_object_instance_id);
        ClassDB::bind_method(
                D_METHOD("instance_set_node_transform", "instance", "transform"),
                &ModelRenderingServer::instance_set_node_transform);
        ClassDB::bind_method(
                D_METHOD("instance_set_instancer", "instance", "instancer"),
                &ModelRenderingServer::instance_set_instancer);
        ClassDB::bind_method(D_METHOD("instance_get_aabb", "instance"), &ModelRenderingServer::instance_get_aabb);
        ClassDB::bind_method(
                D_METHOD("instance_get_transform", "instance"), &ModelRenderingServer::instance_get_transform);
        ClassDB::bind_method(
                D_METHOD("instance_has_part", "instance", "part"), &ModelRenderingServer::instance_has_part);
        ClassDB::bind_method(
                D_METHOD("instance_get_part_transform", "instance", "part"),
                &ModelRenderingServer::instance_get_part_transform);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_poses", "instance", "poses"),
                &ModelRenderingServer::instance_set_part_poses);
        ClassDB::bind_method(
                D_METHOD("instance_get_interactive_parts", "instance"),
                &ModelRenderingServer::instance_get_interactive_parts);
        ClassDB::bind_method(
                D_METHOD("instance_get_own_channels", "instance"), &ModelRenderingServer::instance_get_own_channels);
        ClassDB::bind_method(
                D_METHOD("instance_get_part_controls", "instance"), &ModelRenderingServer::instance_get_part_controls);
        ClassDB::bind_method(
                D_METHOD("instance_set_channels", "instance", "channels"),
                &ModelRenderingServer::instance_set_channels);
        ClassDB::bind_method(D_METHOD("glare_set_material", "material"), &ModelRenderingServer::glare_set_material);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_visible", "instance", "part", "visible"),
                &ModelRenderingServer::instance_set_part_visible);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_material_override", "instance", "part", "material"),
                &ModelRenderingServer::instance_set_part_material_override);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_emission_energy", "instance", "part", "energy"),
                &ModelRenderingServer::instance_set_part_emission_energy);
        ClassDB::bind_method(
                D_METHOD("instance_set_emission_energy", "instance", "energy"),
                &ModelRenderingServer::instance_set_emission_energy);
        ClassDB::bind_method(
                D_METHOD("instance_set_layer_mask", "instance", "mask"),
                &ModelRenderingServer::instance_set_layer_mask);
        ClassDB::bind_method(
                D_METHOD("instance_set_space", "instance", "space"), &ModelRenderingServer::instance_set_space);
        ClassDB::bind_method(
                D_METHOD("instance_set_smoke_intensity", "instance", "intensity"),
                &ModelRenderingServer::instance_set_smoke_intensity);
        ClassDB::bind_method(
                D_METHOD("instance_set_replaceable_textures", "instance", "textures"),
                &ModelRenderingServer::instance_set_replaceable_textures);
        ClassDB::bind_method(
                D_METHOD("instance_set_painting", "instance", "painting"),
                &ModelRenderingServer::instance_set_painting);
        ClassDB::bind_method(
                D_METHOD("instance_set_painting_materials", "instance", "materials"),
                &ModelRenderingServer::instance_set_painting_materials);
        ClassDB::bind_method(
                D_METHOD("instance_set_repeat_count", "instance", "count"),
                &ModelRenderingServer::instance_set_repeat_count);
        ClassDB::bind_method(D_METHOD("world_get_channels"), &ModelRenderingServer::world_get_channels);
        ClassDB::bind_method(
                D_METHOD("instance_get_materials", "instance"), &ModelRenderingServer::instance_get_materials);
        ClassDB::bind_method(D_METHOD("instance_get_repeat", "instance"), &ModelRenderingServer::instance_get_repeat);
        ClassDB::bind_method(
                D_METHOD("instance_set_material_overrides", "instance", "overrides"),
                &ModelRenderingServer::instance_set_material_overrides);
        ClassDB::bind_method(
                D_METHOD("instance_has_light", "instance", "light"), &ModelRenderingServer::instance_has_light);
        ClassDB::bind_method(
                D_METHOD("instance_set_lights_state", "instance", "lights_state"),
                &ModelRenderingServer::instance_set_lights_state);
        ClassDB::bind_method(
                D_METHOD("instance_set_lights_dimmed", "instance", "lights_dimmed", "multiplier"),
                &ModelRenderingServer::instance_set_lights_dimmed);
        ClassDB::bind_method(
                D_METHOD("instance_set_lights_colors", "instance", "lights_colors"),
                &ModelRenderingServer::instance_set_lights_colors);
        ClassDB::bind_method(
                D_METHOD("instance_attach_signal_head", "instance", "signal_head"),
                &ModelRenderingServer::instance_attach_signal_head);
        ClassDB::bind_method(
                D_METHOD("signal_head_get_instance", "signal_head"), &ModelRenderingServer::signal_head_get_instance);
        ClassDB::bind_method(
                D_METHOD("instance_set_material_overlay", "instance", "material"),
                &ModelRenderingServer::instance_set_material_overlay);
        ClassDB::bind_method(
                D_METHOD("instance_set_skins", "instance", "skins"), &ModelRenderingServer::instance_set_skins);
        ClassDB::bind_method(
                D_METHOD("instance_find_nearest_hit", "from", "to"), &ModelRenderingServer::instance_find_nearest_hit);
        ClassDB::bind_method(
                D_METHOD("instance_set_shader_parameter", "instance", "name", "value"),
                &ModelRenderingServer::instance_set_shader_parameter);
        ClassDB::bind_method(
                D_METHOD("instance_get_material_overlay", "instance"),
                &ModelRenderingServer::instance_get_material_overlay);
        ClassDB::bind_method(
                D_METHOD("instance_intersect_segment", "instance", "from", "to"),
                &ModelRenderingServer::instance_intersect_segment);
        ClassDB::bind_method(
                D_METHOD("instance_part_intersect_segment", "instance", "part", "from", "to"),
                &ModelRenderingServer::instance_part_intersect_segment);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_material_overlay", "instance", "part", "material"),
                &ModelRenderingServer::instance_set_part_material_overlay);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_rotation_control", "instance", "part", "control"),
                &ModelRenderingServer::instance_set_part_rotation_control);

        BIND_ENUM_CONSTANT(INSTANCER_OPTIMIZED);
        BIND_ENUM_CONSTANT(INSTANCER_NODES);
        BIND_ENUM_CONSTANT(INSTANCER_EDITABLE_NODES);
        BIND_ENUM_CONSTANT(INSTANCE_KIND_STATIC);
        BIND_ENUM_CONSTANT(INSTANCE_KIND_DYNAMIC);
        BIND_ENUM_CONSTANT(CLOCK_RATE_NONE);
        BIND_ENUM_CONSTANT(CLOCK_RATE_MINUTE);
        BIND_ENUM_CONSTANT(CLOCK_RATE_SECOND);
        BIND_ENUM_CONSTANT(CLOCK_RATE_STEP);

        ADD_SIGNAL(MethodInfo(instance_freed_signal, PropertyInfo(Variant::RID, "instance")));
        ADD_SIGNAL(MethodInfo(
                instance_channels_changed_signal, PropertyInfo(Variant::RID, "instance"),
                PropertyInfo(Variant::DICTIONARY, "channels")));
        ADD_SIGNAL(MethodInfo(instance_built_signal, PropertyInfo(Variant::RID, "instance")));
        ADD_SIGNAL(MethodInfo(instance_cleared_signal, PropertyInfo(Variant::RID, "instance")));
    }

    ModelRenderingServer *ModelRenderingServer::get_instance() {
        return singleton;
    }

    ModelRenderingServer::ModelRenderingServer() {
        singleton = this;
        SceneryStreamingServer *streaming = SceneryStreamingServer::get_instance();
        ERR_FAIL_NULL(streaming);
        streaming->content_set_consumer(
                SceneryStreamingProvider::CONTENT_MODELS, callable_mp(this, &ModelRenderingServer::_adopt_model),
                callable_mp(this, &ModelRenderingServer::instance_free));
    }

    ModelRenderingServer::~ModelRenderingServer() {
        singleton = nullptr;
    }

    /// A placement's model, its lights, its repeated part's copies and its channels as the placement gives them
    RID ModelRenderingServer::_adopt_model(const Ref<SceneryModelPlacement> &p_placement, const RID &p_scenario) {
        ERR_FAIL_COND_V(p_placement.is_null(), RID());
        const RID instance = instance_register(
                p_placement->get_rendering_backend(), p_placement->get_model(), p_placement->get_skins(),
                p_placement->get_transform(), p_placement->get_range_min(), p_placement->get_range_max(), p_scenario);
        if (instance.is_valid() && !p_placement->get_lights_state().is_empty()) {
            instance_set_lights_state(instance, p_placement->get_lights_state());
        }
        if (instance.is_valid() && !p_placement->get_lights_colors().is_empty()) {
            instance_set_lights_colors(instance, p_placement->get_lights_colors());
        }
        if (instance.is_valid() && p_placement->get_repeat_count() > 0) {
            instance_set_repeat_count(instance, p_placement->get_repeat_count());
        }
        if (instance.is_valid() && !p_placement->get_channels().is_empty()) {
            instance_set_channels(instance, p_placement->get_channels());
        }
        return instance;
    }

    void ModelRenderingServer::backend_register(const StringName &p_name, const uint64_t p_backend_id) {
        ModelRenderingBackend *backend =
                Object::cast_to<ModelRenderingBackend>(ObjectDB::get_instance(ObjectID(p_backend_id)));
        ERR_FAIL_NULL(backend);
        if (!backends.provider_register(p_name, p_backend_id)) {
            return;
        }
        backend->glare_set_material(glare_material);
        backend->connect(
                ModelRenderingBackend::instance_created_signal,
                callable_mp(this, &ModelRenderingServer::_on_instance_created).bind(p_name));
        backend->connect(
                ModelRenderingBackend::instance_built_signal,
                callable_mp(this, &ModelRenderingServer::_on_instance_built));
        backend->connect(
                ModelRenderingBackend::instance_cleared_signal,
                callable_mp(this, &ModelRenderingServer::_on_instance_cleared));
        backend->connect(
                ModelRenderingBackend::instance_freed_signal,
                callable_mp(this, &ModelRenderingServer::_on_instance_freed));
        if (StringName(ProjectSettings::get_singleton()->get_setting(BACKEND_SETTING)) == p_name) {
            default_backend = p_name;
        }
    }

    void ModelRenderingServer::backend_unregister(const StringName &p_name, const uint64_t p_backend_id) {
        ModelRenderingBackend *backend = Object::cast_to<ModelRenderingBackend>(backends.provider_get_object(p_name));
        if (backend == nullptr || !backends.provider_unregister(p_name, p_backend_id)) {
            return;
        }
        backend->disconnect(
                ModelRenderingBackend::instance_created_signal,
                callable_mp(this, &ModelRenderingServer::_on_instance_created).bind(p_name));
        backend->disconnect(
                ModelRenderingBackend::instance_built_signal,
                callable_mp(this, &ModelRenderingServer::_on_instance_built));
        backend->disconnect(
                ModelRenderingBackend::instance_cleared_signal,
                callable_mp(this, &ModelRenderingServer::_on_instance_cleared));
        backend->disconnect(
                ModelRenderingBackend::instance_freed_signal,
                callable_mp(this, &ModelRenderingServer::_on_instance_freed));
        LocalVector<RID> forgotten;
        for (const KeyValue<RID, ModelRenderingBackend *> &entry: instance_backends) {
            if (entry.value == backend) {
                forgotten.push_back(entry.key);
            }
        }
        for (const RID &instance: forgotten) {
            instance_backends.erase(instance);
        }
        if (default_backend == p_name) {
            default_backend = StringName();
        }
    }

    uint64_t ModelRenderingServer::backend_get(const StringName &p_name) const {
        return backends.provider_get(p_name);
    }

    PackedStringArray ModelRenderingServer::backend_get_list() const {
        return backends.provider_get_list();
    }

    TypedArray<Dictionary> ModelRenderingServer::light_get_list() const {
        TypedArray<Dictionary> lights;
        for (const String &name: backends.provider_get_list()) {
            const TypedArray<Dictionary> backend_lights =
                    Object::cast_to<ModelRenderingBackend>(backends.provider_get_object(name))->light_get_list();
            for (int index = 0; index < backend_lights.size(); ++index) {
                Dictionary light = backend_lights[index];
                light[LIGHT_BACKEND] = name;
                lights.push_back(light);
            }
        }
        return lights;
    }

    /// Read on the streaming worker threads as well: the backends are registered as the servers are
    /// made, before any model is loaded
    ModelRenderingBackend *ModelRenderingServer::_get_backend(const StringName &p_provider) const {
        const StringName &name = p_provider.is_empty() ? default_backend : p_provider;
        ModelRenderingBackend *backend = Object::cast_to<ModelRenderingBackend>(backends.provider_get_object(name));
        ERR_FAIL_NULL_V_MSG(backend, nullptr, "No model rendering backend: \"" + name + "\"");
        return backend;
    }

    ModelRenderingBackend *ModelRenderingServer::_get_instance_backend(const RID &p_instance) const {
        ModelRenderingBackend *const *found = instance_backends.getptr(p_instance);
        return found != nullptr ? *found : nullptr;
    }

    void ModelRenderingServer::_on_instance_created(const RID &p_instance, const StringName &p_backend) {
        ModelRenderingBackend *backend =
                Object::cast_to<ModelRenderingBackend>(backends.provider_get_object(p_backend));
        ERR_FAIL_NULL(backend);
        instance_backends[p_instance] = backend;
    }

    void ModelRenderingServer::_on_instance_built(const RID &p_instance) {
        built_instances.insert(p_instance);
        {
            MutexLock lock(motions_mutex);
            motions_stale.insert(p_instance);
        }
        callable_mp(this, &ModelRenderingServer::_set_animating).call_deferred(true);
        emit_signal(instance_built_signal, p_instance);
    }

    /// No longer built, and so no longer searched (instance_find_nearest_hit()) - what is built of it,
    /// its model too, is gone (#69)
    void ModelRenderingServer::_on_instance_cleared(const RID &p_instance) {
        built_instances.erase(p_instance);
        _clock_forget(p_instance);
        emit_signal(instance_cleared_signal, p_instance);
    }

    void ModelRenderingServer::_on_instance_freed(const RID &p_instance) {
        {
            MutexLock lock(motions_mutex);
            motions_stale.erase(p_instance);
        }
        motions.erase(p_instance);
        instance_backends.erase(p_instance);
        built_instances.erase(p_instance);
        hidden_instances.erase(p_instance);
        _clock_forget(p_instance);
        emit_signal(instance_freed_signal, p_instance);
    }

    Ref<Resource> ModelRenderingServer::model_load(const StringName &p_provider, const String &p_name) {
        ModelRenderingBackend *backend = _get_backend(p_provider);
        ERR_FAIL_NULL_V(backend, Ref<Resource>());
        return backend->model_load(p_name);
    }

    Ref<Resource> ModelRenderingServer::model_load_uri(const String &p_uri) {
        String path;
        ModelRenderingBackend *backend = Object::cast_to<ModelRenderingBackend>(backends.provider_resolve(p_uri, path));
        return backend != nullptr ? backend->model_load(path) : Ref<Resource>();
    }

    Variant ModelRenderingServer::material_preload(
            const StringName &p_provider, const Ref<Resource> &p_model, const String &p_data_path,
            const PackedStringArray &p_skins, const int p_max_texture_size) {
        ModelRenderingBackend *backend = _get_backend(p_provider);
        ERR_FAIL_NULL_V(backend, Variant());
        return backend->material_preload(p_model, p_data_path, p_skins, p_max_texture_size);
    }

    RID ModelRenderingServer::instance_create(
            const StringName &p_provider, const Ref<Resource> &p_model, const Instancer p_instancer,
            const InstanceKind p_instance_kind) {
        ModelRenderingBackend *backend = _get_backend(p_provider);
        ERR_FAIL_NULL_V(backend, RID());
        return backend->instance_create(p_model, p_instancer, p_instance_kind);
    }

    RID ModelRenderingServer::instance_register(
            const StringName &p_provider, const String &p_name, const PackedStringArray &p_skins,
            const Transform3D &p_transform, const float p_range_begin, const float p_range_end, const RID &p_scenario) {
        ModelRenderingBackend *backend = _get_backend(p_provider);
        ERR_FAIL_NULL_V(backend, RID());
        return backend->instance_register(p_name, p_skins, p_transform, p_range_begin, p_range_end, p_scenario);
    }

    RID ModelRenderingServer::instance_register_uri(
            const String &p_uri, const PackedStringArray &p_skins, const Transform3D &p_transform,
            const float p_range_begin, const float p_range_end, const RID &p_scenario) {
        String path;
        ModelRenderingBackend *backend = Object::cast_to<ModelRenderingBackend>(backends.provider_resolve(p_uri, path));
        return backend != nullptr
                       ? backend->instance_register(path, p_skins, p_transform, p_range_begin, p_range_end, p_scenario)
                       : RID();
    }

    void ModelRenderingServer::instance_free(const RID &p_instance) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_free(p_instance);
    }

    void ModelRenderingServer::instance_build(const RID &p_instance) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_build(p_instance);
    }

    void ModelRenderingServer::instance_set_options(
            const RID &p_instance, const String &p_data_path, const PackedStringArray &p_skins,
            const Array &p_exclude_node_names, const bool p_force_alpha,
            const TypedArray<NodePath> &p_force_alpha_part_paths, const int p_max_texture_size,
            const bool p_low_poly_interior) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_options(
                p_instance, p_data_path, p_skins, p_exclude_node_names, p_force_alpha, p_force_alpha_part_paths,
                p_max_texture_size, p_low_poly_interior);
    }

    void ModelRenderingServer::instance_set_scenario(const RID &p_instance, const RID &p_scenario) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_scenario(p_instance, p_scenario);
    }

    void ModelRenderingServer::instance_set_transform(const RID &p_instance, const Transform3D &p_transform) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_transform(p_instance, p_transform);
    }

    void ModelRenderingServer::instance_set_visible(const RID &p_instance, const bool p_visible) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_visible(p_instance, p_visible);
        if (p_visible) {
            hidden_instances.erase(p_instance);
        } else {
            hidden_instances.insert(p_instance);
        }
    }

    void ModelRenderingServer::instance_attach_object_instance_id(const RID &p_instance, const uint64_t p_id) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_attach_object_instance_id(p_instance, p_id);
    }

    void ModelRenderingServer::instance_set_node_transform(const RID &p_instance, const Transform3D &p_transform) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_node_transform(p_instance, p_transform);
    }

    void ModelRenderingServer::instance_set_instancer(const RID &p_instance, const Instancer p_instancer) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_instancer(p_instance, p_instancer);
    }

    AABB ModelRenderingServer::instance_get_aabb(const RID &p_instance) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, AABB());
        return backend->instance_get_aabb(p_instance);
    }

    Transform3D ModelRenderingServer::instance_get_transform(const RID &p_instance) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, Transform3D());
        return backend->instance_get_transform(p_instance);
    }

    bool ModelRenderingServer::instance_has_part(const RID &p_instance, const String &p_part) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, false);
        return backend->instance_has_part(p_instance, p_part);
    }

    Transform3D ModelRenderingServer::instance_get_part_transform(const RID &p_instance, const String &p_part) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, Transform3D());
        return backend->instance_get_part_transform(p_instance, p_part);
    }

    void ModelRenderingServer::instance_set_part_poses(const RID &p_instance, const Dictionary &p_poses) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_part_poses(p_instance, p_poses);
    }

    void ModelRenderingServer::glare_set_material(const Ref<Material> &p_material) {
        glare_material = p_material;
        for (const String &name: backends.provider_get_list()) {
            Object::cast_to<ModelRenderingBackend>(backends.provider_get_object(name))->glare_set_material(p_material);
        }
    }

    /// The parts turned over a time move to their channels' values from the next frame on
    void ModelRenderingServer::instance_set_channels(const RID &p_instance, const Dictionary &p_channels) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        InstanceMotion &motion = motions[p_instance];
        motion.channels = p_channels.duplicate();
        motion.moving = !motion.parts.is_empty();
        backend->instance_set_channels(p_instance, p_channels);
        emit_signal(instance_channels_changed_signal, p_instance, p_channels);
        if (motion.moving) {
            _set_animating(true);
        }
    }

    TypedArray<Dictionary> ModelRenderingServer::instance_get_part_controls(const RID &p_instance) const {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, {});
        return backend->instance_get_part_controls(p_instance);
    }

    Dictionary ModelRenderingServer::instance_get_interactive_parts(const RID &p_instance) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, Dictionary());
        return backend->instance_get_interactive_parts(p_instance);
    }

    Dictionary ModelRenderingServer::instance_get_own_channels(const RID &p_instance) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, Dictionary());
        return backend->instance_get_own_channels(p_instance);
    }

    Dictionary ModelRenderingServer::_clock_channels(const double p_hours) {
        Dictionary channels;
        channels[CLOCK_HOUR24_CHANNEL] = p_hours;
        channels[CLOCK_HOUR12_CHANNEL] = Math::fmod(p_hours, HOURS_OF_A_DIAL);
        channels[CLOCK_MINUTE_CHANNEL] = Math::fmod(
                p_hours * static_cast<double>(Units::MINUTES_PER_HOUR), static_cast<double>(Units::MINUTES_PER_HOUR));
        channels[CLOCK_SECOND_CHANNEL] = Math::fmod(
                p_hours * static_cast<double>(Units::SECONDS_PER_HOUR), static_cast<double>(Units::SECONDS_PER_MINUTE));
        return channels;
    }

    void ModelRenderingServer::_clock_read(const RID &p_instance) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        const SimulationServer *simulation = SimulationServer::get_instance();
        if (backend == nullptr || simulation == nullptr) {
            return;
        }
        const ClockRate rate = backend->instance_get_clock_rate(p_instance);
        {
            MutexLock lock(clock_mutex);
            for (HashSet<RID> &listeners: clock_listeners) {
                listeners.erase(p_instance);
            }
            if (rate == CLOCK_RATE_NONE) {
                return;
            }
            clock_listeners[rate].insert(p_instance);
        }
        backend->instance_set_world_channels(p_instance, _clock_channels(simulation->get_time_of_day()));
        _clock_listening_update();
    }

    /// Of any thread: no longer listening - the clock left alone on the main thread once none is
    void ModelRenderingServer::_clock_forget(const RID &p_instance) {
        MutexLock lock(clock_mutex);
        bool listened = false;
        for (HashSet<RID> &listeners: clock_listeners) {
            listened = listeners.erase(p_instance) || listened;
        }
        if (listened) {
            callable_mp(this, &ModelRenderingServer::_clock_listening_update).call_deferred();
        }
    }

    void ModelRenderingServer::_clock_listening_update() {
        SimulationServer *simulation = SimulationServer::get_instance();
        if (simulation == nullptr) {
            return;
        }
        bool listened = false;
        {
            MutexLock lock(clock_mutex);
            for (const HashSet<RID> &listeners: clock_listeners) {
                listened = listened || !listeners.is_empty();
            }
        }
        if (listened == clock_listening) {
            return;
        }
        clock_listening = listened;
        const Callable changed = callable_mp(this, &ModelRenderingServer::_on_time_of_day_changed);
        const Callable advanced = callable_mp(this, &ModelRenderingServer::_on_simulation_advanced);
        if (listened) {
            simulation->connect(SimulationServer::time_of_day_changed_signal, changed);
            simulation->connect(SimulationServer::simulation_advanced_signal, advanced);
            return;
        }
        simulation->disconnect(SimulationServer::time_of_day_changed_signal, changed);
        simulation->disconnect(SimulationServer::simulation_advanced_signal, advanced);
    }

    void ModelRenderingServer::_clock_tell(const ClockRate p_rate, const Dictionary &p_channels) {
        HashSet<RID> listeners;
        {
            MutexLock lock(clock_mutex);
            if (clock_listeners[p_rate].is_empty()) {
                return;
            }
            listeners = clock_listeners[p_rate];
        }
        // the camera of the world drawn; none (an editor's view of its own) tells every listener
        const SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
        const Camera3D *camera = tree != nullptr ? tree->get_root()->get_camera_3d() : nullptr;
        const Vector3 eye = camera != nullptr ? camera->get_global_position() : Vector3();
        for (const RID &instance: listeners) {
            ModelRenderingBackend *backend = _get_instance_backend(instance);
            if (backend == nullptr || hidden_instances.has(instance) ||
                (camera != nullptr &&
                 backend->instance_get_transform(instance).origin.distance_to(eye) > CLOCK_DISTANCE)) {
                continue;
            }
            backend->instance_set_world_channels(instance, p_channels);
        }
    }

    /// The time set, or a minute passed: every listener told
    void ModelRenderingServer::_on_time_of_day_changed() {
        const SimulationServer *simulation = SimulationServer::get_instance();
        const double hours = simulation->get_time_of_day();
        clock_second = static_cast<int64_t>(Math::floor(hours * static_cast<double>(Units::SECONDS_PER_HOUR)));
        const Dictionary channels = _clock_channels(hours);
        for (const ClockRate rate: {CLOCK_RATE_MINUTE, CLOCK_RATE_SECOND, CLOCK_RATE_STEP}) {
            _clock_tell(rate, channels);
        }
    }

    /// A step of the simulation: its listeners told, those of the second as one passes
    void ModelRenderingServer::_on_simulation_advanced(const double /* p_seconds */) {
        const SimulationServer *simulation = SimulationServer::get_instance();
        const double hours = simulation->get_time_of_day();
        const Dictionary channels = _clock_channels(hours);
        const int64_t second = static_cast<int64_t>(Math::floor(hours * static_cast<double>(Units::SECONDS_PER_HOUR)));
        if (second != clock_second) {
            clock_second = second;
            _clock_tell(CLOCK_RATE_SECOND, channels);
        }
        _clock_tell(CLOCK_RATE_STEP, channels);
    }

    void ModelRenderingServer::_motions_read(const RID &p_instance) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        if (backend == nullptr) {
            return;
        }
        const TypedArray<Dictionary> controls = backend->instance_get_part_controls(p_instance);
        if (controls.is_empty() && !motions.has(p_instance)) {
            return;
        }
        InstanceMotion &motion = motions[p_instance];
        HashMap<StringName, double> stood;
        for (const PartMotion &part: motion.parts) {
            stood[part.part] = part.level;
        }
        motion.parts.clear();
        Dictionary levels;
        for (int64_t index = 0; index < controls.size(); ++index) {
            const Dictionary control = controls[index];
            const double time = control.get("time", 0.0);
            if (time <= 0.0) {
                continue;
            }
            PartMotion part;
            part.part = control.get("part", StringName());
            part.source = control.get("source", StringName());
            part.time = time;
            part.default_value = control.get("default", 0.0);
            part.easing = control.get("easing", 1.0);
            const double *level = stood.getptr(part.part);
            part.level = level != nullptr ? *level
                                          : static_cast<double>(motion.channels.get(part.source, part.default_value));
            part.from = part.level;
            part.to = part.level;
            levels[part.part] = part.level;
            motion.parts.push_back(part);
        }
        motion.moving = !motion.parts.is_empty();
        if (motion.parts.is_empty() && motion.channels.is_empty()) {
            motions.erase(p_instance);
            return;
        }
        if (!levels.is_empty()) {
            backend->instance_set_part_levels(p_instance, levels);
        }
    }

    void ModelRenderingServer::_set_animating(const bool p_animating) {
        if (animating == p_animating) {
            return;
        }
        SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
        if (tree == nullptr) {
            return;
        }
        animating = p_animating;
        if (animating) {
            const SimulationServer *simulation = SimulationServer::get_instance();
            animation_time = simulation != nullptr ? simulation->simulation_get_time() : 0.0;
            tree->connect("process_frame", callable_mp(this, &ModelRenderingServer::_animate));
            return;
        }
        tree->disconnect("process_frame", callable_mp(this, &ModelRenderingServer::_animate));
    }

    /// Each part on its way moved towards its channel's value by the simulation's time since the last
    /// frame - none while the simulation stands; the frame's own time in the editor, which has none
    void ModelRenderingServer::_animate() {
        HashSet<RID> stale;
        {
            MutexLock lock(motions_mutex);
            stale = motions_stale;
            motions_stale.clear();
        }
        for (const RID &instance: stale) {
            _motions_read(instance);
            _clock_read(instance);
        }
        double seconds = 0.0;
        if (Engine::get_singleton()->is_editor_hint()) {
            const SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
            seconds = tree != nullptr ? tree->get_root()->get_process_delta_time() : 0.0;
        } else if (const SimulationServer *simulation = SimulationServer::get_instance(); simulation != nullptr) {
            const double now = simulation->simulation_get_time();
            seconds = MAX(0.0, now - animation_time);
            animation_time = now;
        }
        bool moving = false;
        for (KeyValue<RID, InstanceMotion> &entry: motions) {
            InstanceMotion &motion = entry.value;
            if (!motion.moving) {
                continue;
            }
            Dictionary levels;
            motion.moving = false;
            for (PartMotion &part: motion.parts) {
                const double target = motion.channels.get(part.source, part.default_value);
                if (part.level == target) {
                    continue;
                }
                // a move to another value: from where it stands, over its time for each unit of it
                if (target != part.to) {
                    part.from = part.level;
                    part.to = target;
                    part.progress = 0.0;
                }
                part.progress = MIN(1.0, part.progress + (seconds / (part.time * Math::abs(part.to - part.from))));
                const double eased = UtilityFunctions::ease(part.progress, part.easing);
                part.level = part.progress >= 1.0 ? part.to : part.from + ((part.to - part.from) * eased);
                levels[part.part] = part.level;
                motion.moving = motion.moving || part.level != target;
            }
            moving = moving || motion.moving;
            ModelRenderingBackend *backend = _get_instance_backend(entry.key);
            if (backend != nullptr && !levels.is_empty()) {
                backend->instance_set_part_levels(entry.key, levels);
            }
        }
        if (!moving) {
            MutexLock lock(motions_mutex);
            if (motions_stale.is_empty()) {
                _set_animating(false);
            }
        }
    }

    void
    ModelRenderingServer::instance_set_part_visible(const RID &p_instance, const String &p_part, const bool p_visible) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_part_visible(p_instance, p_part, p_visible);
    }

    void ModelRenderingServer::instance_set_part_material_override(
            const RID &p_instance, const String &p_part, const Ref<Material> &p_material) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_part_material_override(p_instance, p_part, p_material);
    }

    void ModelRenderingServer::instance_set_part_emission_energy(
            const RID &p_instance, const String &p_part, const float p_energy) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_part_emission_energy(p_instance, p_part, p_energy);
    }

    void ModelRenderingServer::instance_set_emission_energy(const RID &p_instance, const float p_energy) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_emission_energy(p_instance, p_energy);
    }

    void ModelRenderingServer::instance_set_layer_mask(const RID &p_instance, const uint32_t p_mask) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_layer_mask(p_instance, p_mask);
    }

    void ModelRenderingServer::instance_set_space(const RID &p_instance, const RID &p_space) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_space(p_instance, p_space);
    }

    void ModelRenderingServer::instance_set_smoke_intensity(const RID &p_instance, const float p_intensity) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_smoke_intensity(p_instance, p_intensity);
    }

    void ModelRenderingServer::instance_set_replaceable_textures(const RID &p_instance, const Dictionary &p_textures) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_replaceable_textures(p_instance, p_textures);
    }

    void ModelRenderingServer::instance_set_painting(const RID &p_instance, const StringName &p_painting) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_painting(p_instance, p_painting);
    }

    void ModelRenderingServer::instance_set_painting_materials(const RID &p_instance, const Dictionary &p_materials) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_painting_materials(p_instance, p_materials);
    }

    TypedArray<Material> ModelRenderingServer::instance_get_materials(const RID &p_instance) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, {});
        return backend->instance_get_materials(p_instance);
    }

    Dictionary ModelRenderingServer::instance_get_repeat(const RID &p_instance) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, {});
        return backend->instance_get_repeat(p_instance);
    }

    void ModelRenderingServer::instance_set_material_overrides(const RID &p_instance, const Dictionary &p_overrides) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_material_overrides(p_instance, p_overrides);
    }

    PackedStringArray ModelRenderingServer::world_get_channels() const {
        return {CLOCK_SECOND_CHANNEL, CLOCK_MINUTE_CHANNEL, CLOCK_HOUR12_CHANNEL, CLOCK_HOUR24_CHANNEL};
    }

    void ModelRenderingServer::instance_set_repeat_count(const RID &p_instance, const int64_t p_count) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_repeat_count(p_instance, p_count);
    }

    bool ModelRenderingServer::instance_has_light(const RID &p_instance, const String &p_light) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, false);
        return backend->instance_has_light(p_instance, p_light);
    }

    void ModelRenderingServer::instance_set_lights_state(const RID &p_instance, const Dictionary &p_lights_state) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_lights_state(p_instance, p_lights_state);
    }

    void ModelRenderingServer::instance_set_lights_dimmed(
            const RID &p_instance, const Dictionary &p_lights_dimmed, const float p_multiplier) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_lights_dimmed(p_instance, p_lights_dimmed, p_multiplier);
    }

    void ModelRenderingServer::instance_set_lights_colors(const RID &p_instance, const Dictionary &p_lights_colors) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_lights_colors(p_instance, p_lights_colors);
    }

    void ModelRenderingServer::instance_attach_signal_head(const RID &p_instance, const RID &p_signal_head) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_attach_signal_head(p_instance, p_signal_head);
    }

    /// The backend that drew the head's instance knows it
    RID ModelRenderingServer::signal_head_get_instance(const RID &p_signal_head) const {
        for (const String &name: backends.provider_get_list()) {
            const RID instance = Object::cast_to<ModelRenderingBackend>(backends.provider_get_object(name))
                                         ->signal_head_get_instance(p_signal_head);
            if (instance.is_valid()) {
                return instance;
            }
        }
        return RID();
    }

    void ModelRenderingServer::instance_set_material_overlay(const RID &p_instance, const Ref<Material> &p_material) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_material_overlay(p_instance, p_material);
    }

    void ModelRenderingServer::instance_set_shader_parameter(
            const RID &p_instance, const StringName &p_name, const Variant &p_value) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_shader_parameter(p_instance, p_name, p_value);
    }

    void ModelRenderingServer::instance_set_skins(const RID &p_instance, const PackedStringArray &p_skins) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_skins(p_instance, p_skins);
    }

    Ref<Material> ModelRenderingServer::instance_get_material_overlay(const RID &p_instance) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, Ref<Material>());
        return backend->instance_get_material_overlay(p_instance);
    }

    Dictionary ModelRenderingServer::instance_intersect_segment(
            const RID &p_instance, const Vector3 &p_from, const Vector3 &p_to) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, Dictionary());
        return backend->instance_intersect_segment(p_instance, p_from, p_to);
    }

    Dictionary ModelRenderingServer::instance_part_intersect_segment(
            const RID &p_instance, const StringName &p_part, const Vector3 &p_from, const Vector3 &p_to) const {
        const ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL_V(backend, Dictionary());
        return backend->instance_part_intersect_segment(p_instance, p_part, p_from, p_to);
    }

    void ModelRenderingServer::instance_set_part_material_overlay(
            const RID &p_instance, const StringName &p_part, const Ref<Material> &p_material) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_part_material_overlay(p_instance, p_part, p_material);
    }

    void ModelRenderingServer::instance_set_part_rotation_control(
            const RID &p_instance, const StringName &p_part, const Dictionary &p_control) {
        ModelRenderingBackend *backend = _get_instance_backend(p_instance);
        ERR_FAIL_NULL(backend);
        backend->instance_set_part_rotation_control(p_instance, p_part, p_control);
    }

    Dictionary ModelRenderingServer::instance_find_nearest_hit(const Vector3 &p_from, const Vector3 &p_to) const {
        Dictionary nearest;
        double nearest_distance = p_from.distance_to(p_to);
        for (const RID &instance: built_instances) {
            if (hidden_instances.has(instance)) {
                continue;
            }
            ModelRenderingBackend *const *backend = instance_backends.getptr(instance);
            if (backend == nullptr) {
                continue;
            }
            // the bounds first: a precise test only for what the segment may meet
            const AABB bounds =
                    (*backend)->instance_get_transform(instance).xform((*backend)->instance_get_aabb(instance));
            if (!bounds.intersects_segment(p_from, p_to)) {
                continue;
            }
            const Dictionary hit = (*backend)->instance_intersect_segment(instance, p_from, p_to);
            if (!hit.is_empty() && static_cast<double>(hit["distance"]) < nearest_distance) {
                nearest_distance = hit["distance"];
                nearest["instance"] = instance;
                nearest["distance"] = nearest_distance;
            }
        }
        return nearest;
    }
} // namespace godot

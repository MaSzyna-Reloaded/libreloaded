#include "rendering/ModelRenderingBackend.hpp"
#include <godot_cpp/core/class_db.hpp>

namespace godot {
    const char *ModelRenderingBackend::instance_created_signal = "instance_created";
    const char *ModelRenderingBackend::instance_built_signal = "instance_built";
    const char *ModelRenderingBackend::instance_cleared_signal = "instance_cleared";
    const char *ModelRenderingBackend::instance_freed_signal = "instance_freed";

    void ModelRenderingBackend::_bind_methods() {
        ClassDB::bind_method(D_METHOD("model_load", "name"), &ModelRenderingBackend::model_load);
        ClassDB::bind_method(
                D_METHOD("material_preload", "model", "data_path", "skins", "max_texture_size"),
                &ModelRenderingBackend::material_preload);
        ClassDB::bind_method(
                D_METHOD("instance_create", "model", "instancer", "instance_kind"),
                &ModelRenderingBackend::instance_create);
        ClassDB::bind_method(
                D_METHOD("instance_register", "name", "skins", "transform", "range_begin", "range_end", "scenario"),
                &ModelRenderingBackend::instance_register);
        ClassDB::bind_method(D_METHOD("instance_free", "instance"), &ModelRenderingBackend::instance_free);
        ClassDB::bind_method(D_METHOD("instance_build", "instance"), &ModelRenderingBackend::instance_build);
        ClassDB::bind_method(
                D_METHOD(
                        "instance_set_options", "instance", "data_path", "skins", "exclude_node_names", "force_alpha",
                        "force_alpha_part_paths", "max_texture_size", "low_poly_interior"),
                &ModelRenderingBackend::instance_set_options, DEFVAL(false));
        ClassDB::bind_method(
                D_METHOD("instance_set_scenario", "instance", "scenario"),
                &ModelRenderingBackend::instance_set_scenario);
        ClassDB::bind_method(
                D_METHOD("instance_set_transform", "instance", "transform"),
                &ModelRenderingBackend::instance_set_transform);
        ClassDB::bind_method(
                D_METHOD("instance_set_visible", "instance", "visible"), &ModelRenderingBackend::instance_set_visible);
        ClassDB::bind_method(
                D_METHOD("instance_attach_object_instance_id", "instance", "id"),
                &ModelRenderingBackend::instance_attach_object_instance_id);
        ClassDB::bind_method(
                D_METHOD("instance_set_node_transform", "instance", "transform"),
                &ModelRenderingBackend::instance_set_node_transform);
        ClassDB::bind_method(
                D_METHOD("instance_set_instancer", "instance", "instancer"),
                &ModelRenderingBackend::instance_set_instancer);
        ClassDB::bind_method(D_METHOD("instance_get_aabb", "instance"), &ModelRenderingBackend::instance_get_aabb);
        ClassDB::bind_method(
                D_METHOD("instance_get_transform", "instance"), &ModelRenderingBackend::instance_get_transform);
        ClassDB::bind_method(
                D_METHOD("instance_has_part", "instance", "part"), &ModelRenderingBackend::instance_has_part);
        ClassDB::bind_method(
                D_METHOD("instance_get_part_transform", "instance", "part"),
                &ModelRenderingBackend::instance_get_part_transform);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_poses", "instance", "poses"),
                &ModelRenderingBackend::instance_set_part_poses);
        ClassDB::bind_method(
                D_METHOD("instance_set_channels", "instance", "channels"),
                &ModelRenderingBackend::instance_set_channels);
        ClassDB::bind_method(
                D_METHOD("instance_get_part_controls", "instance"), &ModelRenderingBackend::instance_get_part_controls);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_levels", "instance", "levels"),
                &ModelRenderingBackend::instance_set_part_levels);
        ClassDB::bind_method(
                D_METHOD("instance_get_interactive_parts", "instance"),
                &ModelRenderingBackend::instance_get_interactive_parts);
        ClassDB::bind_method(
                D_METHOD("instance_get_own_channels", "instance"), &ModelRenderingBackend::instance_get_own_channels);
        ClassDB::bind_method(D_METHOD("light_get_list"), &ModelRenderingBackend::light_get_list);
        ClassDB::bind_method(D_METHOD("glare_set_material", "material"), &ModelRenderingBackend::glare_set_material);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_visible", "instance", "part", "visible"),
                &ModelRenderingBackend::instance_set_part_visible);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_material_override", "instance", "part", "material"),
                &ModelRenderingBackend::instance_set_part_material_override);
        ClassDB::bind_method(
                D_METHOD("instance_set_part_emission_energy", "instance", "part", "energy"),
                &ModelRenderingBackend::instance_set_part_emission_energy);
        ClassDB::bind_method(
                D_METHOD("instance_set_emission_energy", "instance", "energy"),
                &ModelRenderingBackend::instance_set_emission_energy);
        ClassDB::bind_method(
                D_METHOD("instance_set_layer_mask", "instance", "mask"),
                &ModelRenderingBackend::instance_set_layer_mask);
        ClassDB::bind_method(
                D_METHOD("instance_set_space", "instance", "space"), &ModelRenderingBackend::instance_set_space);
        ClassDB::bind_method(
                D_METHOD("instance_set_smoke_intensity", "instance", "intensity"),
                &ModelRenderingBackend::instance_set_smoke_intensity);
        ClassDB::bind_method(
                D_METHOD("instance_set_replaceable_textures", "instance", "textures"),
                &ModelRenderingBackend::instance_set_replaceable_textures);
        ClassDB::bind_method(
                D_METHOD("instance_set_painting", "instance", "painting"),
                &ModelRenderingBackend::instance_set_painting);
        ClassDB::bind_method(
                D_METHOD("instance_set_painting_materials", "instance", "materials"),
                &ModelRenderingBackend::instance_set_painting_materials);
        ClassDB::bind_method(
                D_METHOD("instance_set_repeat_count", "instance", "count"),
                &ModelRenderingBackend::instance_set_repeat_count);
        ClassDB::bind_method(
                D_METHOD("instance_get_materials", "instance"), &ModelRenderingBackend::instance_get_materials);
        ClassDB::bind_method(D_METHOD("instance_get_repeat", "instance"), &ModelRenderingBackend::instance_get_repeat);
        ClassDB::bind_method(
                D_METHOD("instance_set_material_overrides", "instance", "overrides"),
                &ModelRenderingBackend::instance_set_material_overrides);
        ClassDB::bind_method(
                D_METHOD("instance_get_clock_rate", "instance"), &ModelRenderingBackend::instance_get_clock_rate);
        ClassDB::bind_method(
                D_METHOD("instance_set_world_channels", "instance", "channels"),
                &ModelRenderingBackend::instance_set_world_channels);
        ClassDB::bind_method(
                D_METHOD("instance_has_light", "instance", "light"), &ModelRenderingBackend::instance_has_light);
        ClassDB::bind_method(
                D_METHOD("instance_set_lights_state", "instance", "lights_state"),
                &ModelRenderingBackend::instance_set_lights_state);
        ClassDB::bind_method(
                D_METHOD("instance_set_lights_dimmed", "instance", "lights_dimmed", "multiplier"),
                &ModelRenderingBackend::instance_set_lights_dimmed);
        ClassDB::bind_method(
                D_METHOD("instance_attach_signal_head", "instance", "signal_head"),
                &ModelRenderingBackend::instance_attach_signal_head);
        ClassDB::bind_method(
                D_METHOD("signal_head_get_instance", "signal_head"), &ModelRenderingBackend::signal_head_get_instance);
        ClassDB::bind_method(
                D_METHOD("instance_set_material_overlay", "instance", "material"),
                &ModelRenderingBackend::instance_set_material_overlay);
        ClassDB::bind_method(
                D_METHOD("instance_get_material_overlay", "instance"),
                &ModelRenderingBackend::instance_get_material_overlay);
        ClassDB::bind_method(
                D_METHOD("instance_intersect_segment", "instance", "from", "to"),
                &ModelRenderingBackend::instance_intersect_segment);

        ADD_SIGNAL(MethodInfo(instance_created_signal, PropertyInfo(Variant::RID, "instance")));
        ADD_SIGNAL(MethodInfo(instance_freed_signal, PropertyInfo(Variant::RID, "instance")));
        ADD_SIGNAL(MethodInfo(instance_built_signal, PropertyInfo(Variant::RID, "instance")));
        ADD_SIGNAL(MethodInfo(instance_cleared_signal, PropertyInfo(Variant::RID, "instance")));
    }

    void ModelRenderingBackend::instance_set_layer_mask(const RID & /* p_instance */, const uint32_t /* p_mask */) {}

    void ModelRenderingBackend::instance_set_space(const RID & /* p_instance */, const RID & /* p_space */) {}

    void
    ModelRenderingBackend::instance_set_channels(const RID & /* p_instance */, const Dictionary & /* p_channels */) {}

    void ModelRenderingBackend::glare_set_material(const Ref<Material> & /* p_material */) {}

    void
    ModelRenderingBackend::instance_set_smoke_intensity(const RID & /* p_instance */, const float /* p_intensity */) {}

    void ModelRenderingBackend::instance_set_replaceable_textures(
            const RID & /* p_instance */, const Dictionary & /* p_textures */) {}

    void
    ModelRenderingBackend::instance_set_painting(const RID & /* p_instance */, const StringName & /* p_painting */) {}

    void ModelRenderingBackend::instance_set_painting_materials(
            const RID & /* p_instance */, const Dictionary & /* p_materials */) {}

    void ModelRenderingBackend::instance_set_repeat_count(const RID & /* p_instance */, const int64_t /* p_count */) {}

    TypedArray<Material> ModelRenderingBackend::instance_get_materials(const RID & /* p_instance */) const {
        return {};
    }

    Dictionary ModelRenderingBackend::instance_get_repeat(const RID & /* p_instance */) const {
        return {};
    }

    void ModelRenderingBackend::instance_set_material_overrides(
            const RID & /* p_instance */, const Dictionary & /* p_overrides */) {}

    ModelRenderingServer::ClockRate ModelRenderingBackend::instance_get_clock_rate(const RID & /* p_instance */) const {
        return ModelRenderingServer::CLOCK_RATE_NONE;
    }

    void ModelRenderingBackend::instance_set_world_channels(
            const RID & /* p_instance */, const Dictionary & /* p_channels */) {}

    Dictionary ModelRenderingBackend::instance_part_intersect_segment(
            const RID & /* p_instance */, const StringName & /* p_part */, const Vector3 & /* p_from */,
            const Vector3 & /* p_to */) const {
        return {};
    }

    void ModelRenderingBackend::instance_set_part_material_overlay(
            const RID & /* p_instance */, const StringName & /* p_part */, const Ref<Material> & /* p_material */) {}

    void ModelRenderingBackend::instance_set_part_rotation_control(
            const RID & /* p_instance */, const StringName & /* p_part */, const Dictionary & /* p_control */) {}

    TypedArray<Dictionary> ModelRenderingBackend::instance_get_part_controls(const RID & /* p_instance */) const {
        return {};
    }

    void
    ModelRenderingBackend::instance_set_part_levels(const RID & /* p_instance */, const Dictionary & /* p_levels */) {}

    Dictionary ModelRenderingBackend::instance_get_interactive_parts(const RID & /* p_instance */) const {
        return {};
    }

    Dictionary ModelRenderingBackend::instance_get_own_channels(const RID & /* p_instance */) const {
        return {};
    }

    TypedArray<Dictionary> ModelRenderingBackend::light_get_list() const {
        return {};
    }
} // namespace godot

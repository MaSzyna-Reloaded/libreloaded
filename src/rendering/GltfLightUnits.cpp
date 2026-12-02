#include "rendering/GltfLightUnits.hpp"
#include "utils/ReloadedProjectSetting.hpp"

#include <godot_cpp/classes/area_light3d.hpp>
#include <godot_cpp/classes/gltf_light.hpp>
#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/core/math.hpp>

namespace godot {
    namespace {
        /* The model format's lights of a luminous intensity (KHR_lights_punctual's types) */
        const char *const POINT_LIGHT = "point";
        const char *const SPOT_LIGHT = "spot";
        /* The least the candelas of energy 1 are taken as, a setting of none dividing by nothing */
        constexpr double MIN_LIGHT_ENERGY_CANDELA = 1.0;
        const char *const EXTRAS_KEY = "extras";
        /* The glTF's nodes, by their index */
        const char *const NODES_KEY = "nodes";
    } // namespace

    void GltfLightUnits::project_settings_register() {
        ReloadedProjectSetting::add(
                LIGHT_ENERGY_CANDELA_SETTING, DEFAULT_LIGHT_ENERGY_CANDELA, Variant::FLOAT, PROPERTY_HINT_RANGE,
                "1,100000,1,or_greater");
        ReloadedProjectSetting::add(
                LIGHT_VOLUMETRIC_FOG_ENERGY_SETTING, DEFAULT_LIGHT_VOLUMETRIC_FOG_ENERGY, Variant::FLOAT,
                PROPERTY_HINT_RANGE, "0,64,0.1");
        ReloadedProjectSetting::add(
                LIGHT_FALLOFF_CANDELA_SETTING, DEFAULT_LIGHT_FALLOFF_CANDELA, Variant::FLOAT, PROPERTY_HINT_RANGE,
                "1,100000,1,or_greater");
        ReloadedProjectSetting::add(LIGHT_DEFAULT_RANGE_SETTING, DEFAULT_LIGHT_RANGE, Variant::FLOAT);
        ReloadedProjectSetting::add(
                LIGHT_ATTENUATION_SETTING, DEFAULT_LIGHT_ATTENUATION, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,4,0.01");
    }

    /* The lights read, before the scene is made of them */
    Error GltfLightUnits::_import_post_parse(const Ref<GLTFState> &p_state) {
        const ProjectSettings *settings = ProjectSettings::get_singleton();
        const double energy_candela = MAX(
                static_cast<double>(settings->get_setting(LIGHT_ENERGY_CANDELA_SETTING, DEFAULT_LIGHT_ENERGY_CANDELA)),
                MIN_LIGHT_ENERGY_CANDELA);
        const double default_range = settings->get_setting(LIGHT_DEFAULT_RANGE_SETTING, DEFAULT_LIGHT_RANGE);
        const TypedArray<GLTFLight> lights = p_state->get_lights();
        for (int index = 0; index < lights.size(); ++index) {
            const Ref<GLTFLight> light = lights[index];
            const String type = light->get_light_type();
            if (type != POINT_LIGHT && type != SPOT_LIGHT) {
                continue;
            }
            light->set_intensity(static_cast<float>(light->get_intensity() / energy_candela));
            if (!Math::is_finite(light->get_range())) {
                light->set_range(static_cast<float>(default_range));
            }
        }
        return OK;
    }

    /* Taken into every export: Godot leaves out an extension of no preflight of its own */
    Error GltfLightUnits::_export_preflight(const Ref<GLTFState> & /* p_state */, Node * /* p_root */) {
        return OK;
    }

    /* A light written back in the format's units, as _import_post_parse() and _import_node() read it:
     * Godot writes a light's energy as its intensity and its range as it is */
    void GltfLightUnits::_convert_scene_node(
            const Ref<GLTFState> &p_state, const Ref<GLTFNode> &p_gltf_node, Node *p_scene_node) {
        const Light3D *node = Object::cast_to<Light3D>(p_scene_node);
        const TypedArray<GLTFLight> lights = p_state->get_lights();
        const int index = p_gltf_node->get_light();
        if (node == nullptr || index < 0 || index >= lights.size()) {
            return;
        }
        const Ref<GLTFLight> light = lights[index];
        const String type = light->get_light_type();
        if (type != POINT_LIGHT && type != SPOT_LIGHT) {
            return;
        }
        const ProjectSettings *settings = ProjectSettings::get_singleton();
        light->set_intensity(static_cast<float>(node->get_param(Light3D::PARAM_ENERGY) * candela_of(*node)));
        const double default_range = settings->get_setting(LIGHT_DEFAULT_RANGE_SETTING, DEFAULT_LIGHT_RANGE);
        if (Math::is_equal_approx(static_cast<double>(light->get_range()), default_range)) {
            light->set_range(static_cast<float>(Math::INF));
        }
    }

    double GltfLightUnits::candela_of(const Light3D &p_light) {
        const ProjectSettings *settings = ProjectSettings::get_singleton();
        const char *setting = p_light.get_param(Light3D::PARAM_ATTENUATION) > 0.0F ? LIGHT_FALLOFF_CANDELA_SETTING
                                                                                   : LIGHT_ENERGY_CANDELA_SETTING;
        const double fallback = p_light.get_param(Light3D::PARAM_ATTENUATION) > 0.0F ? DEFAULT_LIGHT_FALLOFF_CANDELA
                                                                                     : DEFAULT_LIGHT_ENERGY_CANDELA;
        return MAX(static_cast<double>(settings->get_setting(setting, fallback)), MIN_LIGHT_ENERGY_CANDELA);
    }

    /* A light of its node's shape "area" made an area light (AreaLight3D) in place of its point: its
     * colour, its energy and its range as the point's, its rectangle of area_size, its energy kept
     * whatever its size; nothing of any other node, made as Godot makes it */
    Node3D *GltfLightUnits::_generate_scene_node(
            const Ref<GLTFState> &p_state, const Ref<GLTFNode> &p_gltf_node, Node * /* p_scene_parent */) {
        const int light_index = p_gltf_node->get_light();
        const TypedArray<GLTFLight> lights = p_state->get_lights();
        if (light_index < 0 || light_index >= lights.size()) {
            return nullptr;
        }
        const int64_t index = p_state->get_nodes().find(p_gltf_node);
        const Array nodes = p_state->get_json().get(NODES_KEY, Array());
        if (index < 0 || index >= nodes.size()) {
            return nullptr;
        }
        const Variant extras = Dictionary(nodes[index]).get(EXTRAS_KEY, Variant());
        if (extras.get_type() != Variant::DICTIONARY ||
            String(Dictionary(extras).get(LIGHT_SHAPE_KEY, String())) != LIGHT_SHAPE_AREA) {
            return nullptr;
        }
        const Ref<GLTFLight> light = lights[light_index];
        AreaLight3D *area = memnew(AreaLight3D);
        area->set_name(p_gltf_node->get_name());
        area->set_color(light->get_color().linear_to_srgb());
        area->set_param(Light3D::PARAM_ENERGY, light->get_intensity());
        area->set_param(Light3D::PARAM_RANGE, light->get_range());
        area->set_area_normalize_energy(true);
        const Array size = Dictionary(extras).get(AREA_SIZE_KEY, Array());
        if (size.size() == 2) {
            area->set_area_size(Vector2(size[0], size[1]));
        }
        return area;
    }

    /* A light made of its node: its falloff and its shadows of its node's extras, of any - with the
     * distance of the project's setting of none */
    Error GltfLightUnits::_import_node(
            const Ref<GLTFState> & /* p_state */, const Ref<GLTFNode> & /* p_gltf_node */, const Dictionary &p_json,
            Node *p_node) {
        Light3D *light = Object::cast_to<Light3D>(p_node);
        if (light == nullptr) {
            return OK;
        }
        const Variant extras = p_json.get(EXTRAS_KEY, Variant());
        const Dictionary falloff = extras.get_type() == Variant::DICTIONARY ? Dictionary(extras) : Dictionary();
        light->set_param(
                Light3D::PARAM_ATTENUATION,
                falloff.get(
                        LIGHT_ATTENUATION_KEY, ProjectSettings::get_singleton()->get_setting(
                                                       LIGHT_ATTENUATION_SETTING, DEFAULT_LIGHT_ATTENUATION)));
        // read of the vehicles' candelas (_import_post_parse()); one falling off with the distance of its own
        const double energy_candela =
                MAX(static_cast<double>(ProjectSettings::get_singleton()->get_setting(
                            LIGHT_ENERGY_CANDELA_SETTING, DEFAULT_LIGHT_ENERGY_CANDELA)),
                    MIN_LIGHT_ENERGY_CANDELA);
        light->set_param(
                Light3D::PARAM_ENERGY, light->get_param(Light3D::PARAM_ENERGY) * energy_candela / candela_of(*light));
        if (light->get_param(Light3D::PARAM_ATTENUATION) > 0.0F) {
            light->set_param(
                    Light3D::PARAM_VOLUMETRIC_FOG_ENERGY,
                    ProjectSettings::get_singleton()->get_setting(
                            LIGHT_VOLUMETRIC_FOG_ENERGY_SETTING, DEFAULT_LIGHT_VOLUMETRIC_FOG_ENERGY));
        }
        if (falloff.has(LIGHT_ANGLE_ATTENUATION_KEY)) {
            light->set_param(Light3D::PARAM_SPOT_ATTENUATION, falloff[LIGHT_ANGLE_ATTENUATION_KEY]);
        }
        if (falloff.has(LIGHT_SHADOWS_KEY)) {
            light->set_shadow(falloff[LIGHT_SHADOWS_KEY]);
        }
        return OK;
    }
} // namespace godot

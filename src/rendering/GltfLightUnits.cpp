#include "rendering/GltfLightUnits.hpp"
#include "utils/ReloadedProjectSetting.hpp"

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
    } // namespace

    void GltfLightUnits::project_settings_register() {
        ReloadedProjectSetting::add(
                LIGHT_ENERGY_CANDELA_SETTING, DEFAULT_LIGHT_ENERGY_CANDELA, Variant::FLOAT, PROPERTY_HINT_RANGE,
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

    /* A light made of its node: its falloff of its node's extras, of any - with the distance of the
     * project's setting of none */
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
        if (falloff.has(LIGHT_ANGLE_ATTENUATION_KEY)) {
            light->set_param(Light3D::PARAM_SPOT_ATTENUATION, falloff[LIGHT_ANGLE_ATTENUATION_KEY]);
        }
        return OK;
    }
} // namespace godot

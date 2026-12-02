#pragma once

#include <godot_cpp/classes/gltf_document_extension.hpp>
#include <godot_cpp/classes/gltf_node.hpp>
#include <godot_cpp/classes/gltf_state.hpp>
#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/node.hpp>

namespace godot {
    /* A glTF model's lights (KHR_lights_punctual) in Godot's units, as the model format writes them in
     * the physical ones: a point's or a spot's intensity [cd] over LIGHT_ENERGY_CANDELA_SETTING its
     * energy, a light of no range LIGHT_DEFAULT_RANGE_SETTING far; a directional light [lx] as it
     * is; a light's falloff and its shadows its node's extras give (LIGHT_ATTENUATION_KEY,
     * LIGHT_ANGLE_ATTENUATION_KEY, LIGHT_SHADOWS_KEY) and an area light of its shape (LIGHT_SHAPE_KEY),
     * which the extension has none of. Registered with GLTFDocument as
     * the library starts, it works on every glTF read - imported into a project and its packs, or read at run time -
     * and back on every glTF written of a scene: a light's energy written as its intensity [cd] of the same setting,
     * one LIGHT_DEFAULT_RANGE_SETTING far written of no range, as it was read. A light falling off with the
     * distance (light_attenuation above 0) takes its candelas of LIGHT_FALLOFF_CANDELA_SETTING in place of
     * LIGHT_ENERGY_CANDELA_SETTING - the vehicles' lamps, of none, as they were. */
    class GltfLightUnits : public GLTFDocumentExtension {
            GDCLASS(GltfLightUnits, GLTFDocumentExtension)

        public:
            /// The candelas of a light of energy 1 - a headlight of 3000 cd as bright as a vehicle's lamps
            /// of other models - and how far a light of no range reaches [m]
            static constexpr const char *LIGHT_ENERGY_CANDELA_SETTING = "reloaded/models/light_energy_candela";
            static constexpr double DEFAULT_LIGHT_ENERGY_CANDELA = 3000.0;
            /// The candelas of energy 1 of a light falling off with the distance (its light_attenuation
            /// above 0): its brightness at its source the inverse square of the distance brings down, a
            /// street lamp of 1300 cd lighting the platform 10 m below
            static constexpr const char *LIGHT_FALLOFF_CANDELA_SETTING = "reloaded/models/light_falloff_candela";
            static constexpr double DEFAULT_LIGHT_FALLOFF_CANDELA = 100.0;
            /// How much a light falling off with the distance - a street lamp's - lights the volumetric fog
            /// (Light3D's PARAM_VOLUMETRIC_FOG_ENERGY): the glow about it in the mist, as libmaszyna's
            /// scenery lamps; a light of none - a vehicle's lamp - as Godot reads it
            static constexpr const char *LIGHT_VOLUMETRIC_FOG_ENERGY_SETTING =
                    "reloaded/scenery/lights/volumetric_fog_energy";
            static constexpr double DEFAULT_LIGHT_VOLUMETRIC_FOG_ENERGY = 4.0;
            static constexpr const char *LIGHT_DEFAULT_RANGE_SETTING = "reloaded/models/light_default_range";
            static constexpr double DEFAULT_LIGHT_RANGE = 60.0;
            /// A light's node's extras of its falloff: how it dims with the distance (Light3D's
            /// PARAM_ATTENUATION - 0 none, as a lamp of a constant brightness to its range; 2 the
            /// physical, Godot's reading of a light of none) and towards its cone's edge
            /// (PARAM_SPOT_ATTENUATION)
            static constexpr const char *LIGHT_ATTENUATION_KEY = "light_attenuation";
            /// How a light of no falloff of its own dims with the distance: none by default, a lamp as
            /// bright to its range as at its source - the physical 2 dims it to nothing a few metres off
            static constexpr const char *LIGHT_ATTENUATION_SETTING = "reloaded/models/light_attenuation";
            static constexpr double DEFAULT_LIGHT_ATTENUATION = 0.0;
            static constexpr const char *LIGHT_ANGLE_ATTENUATION_KEY = "light_angle_attenuation";
            /// Whether a light casts shadows, of its node's extras: as Godot reads a light of none, not
            static constexpr const char *LIGHT_SHADOWS_KEY = "light_shadows";
            /// A light's shape of its node's extras, which the format's lights have none of: "area", a
            /// rectangle of area_size [m, its X by its Y] shining along its -Z (AreaLight3D), its
            /// intensity [cd] as a point's, its energy kept whatever its size
            static constexpr const char *LIGHT_SHAPE_KEY = "light_shape";
            static constexpr const char *LIGHT_SHAPE_AREA = "area";
            static constexpr const char *AREA_SIZE_KEY = "area_size";

        protected:
            static void _bind_methods() {}

        public:
            /// The candelas of energy 1 of a light: of one falling off with the distance, of one of none - as
            /// a light's intensity [cd] and its energy are told of each other wherever one is set
            static double candela_of(const Light3D &p_light);
            static void project_settings_register();

            Error _import_post_parse(const Ref<GLTFState> &p_state) override;
            Error _export_preflight(const Ref<GLTFState> &p_state, Node *p_root) override;
            void _convert_scene_node(
                    const Ref<GLTFState> &p_state, const Ref<GLTFNode> &p_gltf_node, Node *p_scene_node) override;
            Node3D *_generate_scene_node(
                    const Ref<GLTFState> &p_state, const Ref<GLTFNode> &p_gltf_node, Node *p_scene_parent) override;
            Error _import_node(
                    const Ref<GLTFState> &p_state, const Ref<GLTFNode> &p_gltf_node, const Dictionary &p_json,
                    Node *p_node) override;
    };
} // namespace godot

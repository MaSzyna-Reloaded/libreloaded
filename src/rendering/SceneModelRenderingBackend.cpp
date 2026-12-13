#include "rendering/GltfAnimationExtras.hpp"
#include "rendering/GltfAudioEmitters.hpp"
#include "rendering/GltfMaterialsVariants.hpp"
#include "rendering/SceneModelRenderingBackend.hpp"
#include "rendering/SmokeServer.hpp"
#include "scenery/SceneryStreamingServer.hpp"
#include "signalling/SignallingServer.hpp"
#include "simulation/SimulationServer.hpp"
#include "utils/ReloadedProjectSetting.hpp"
#include <godot_cpp/classes/animation_player.hpp>
#include <godot_cpp/classes/area_light3d.hpp>

#include <godot_cpp/classes/base_material3d.hpp>
#include <godot_cpp/classes/camera3d.hpp>
#include <godot_cpp/classes/collision_object3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/geometry3d.hpp>
#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/gltf_document.hpp>
#include <godot_cpp/classes/gltf_state.hpp>
#include <godot_cpp/classes/light3d.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/physics_server3d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/reflection_probe.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/spot_light3d.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
    SceneModelRenderingBackend::SceneModelRenderingBackend() {
        glare_mesh.instantiate();
        SceneryStreamingServer *streaming = SceneryStreamingServer::get_instance();
        ERR_FAIL_NULL(streaming);
        // the scenes are loaded as a placement is built, on the main thread: nothing is read ahead
        stream_owner = streaming->owner_create(
                "scene models", Callable(), callable_mp(this, &SceneModelRenderingBackend::_stream_build),
                callable_mp(this, &SceneModelRenderingBackend::_stream_clear));
        // its lenses of no channel follow the light of the surroundings
        SimulationServer *simulation = SimulationServer::get_instance();
        ERR_FAIL_NULL(simulation);
        simulation->connect(
                SimulationServer::light_level_changed_signal,
                callable_mp(this, &SceneModelRenderingBackend::_on_light_level_changed));
    }

    /// The light of the surroundings changed: each instance of a lens or a light of no channel lit or
    /// put out anew, as a channel's value would
    void SceneModelRenderingBackend::project_settings_register() {
        ReloadedProjectSetting::add(
                SCENERY_LIGHT_ENERGY_SETTING, DEFAULT_SCENERY_LIGHT_ENERGY, Variant::FLOAT, PROPERTY_HINT_RANGE,
                "0,1000,0.1,or_greater");
        ReloadedProjectSetting::add(
                SCENERY_LIGHT_VOLUMETRIC_FOG_ENERGY_SETTING, DEFAULT_SCENERY_LIGHT_VOLUMETRIC_FOG_ENERGY,
                Variant::FLOAT, PROPERTY_HINT_RANGE, "0,64,0.1");
    }

    void SceneModelRenderingBackend::_on_light_level_changed(double /*p_light_level*/) {
        for (KeyValue<RID, InstanceData> &item: instances) {
            // of a light lit by the light of the surroundings - of its mode, or of one a placing may give
            bool of_ambient_light = false;
            for (const LensControl &control: item.value.lens_controls) {
                of_ambient_light = of_ambient_light || control.timing.mode == LIGHT_MODE_DAYLIGHT ||
                                   control.timing.mode == LIGHT_MODE_HOURS || !control.group.is_empty();
            }
            for (const LightControl &control: item.value.light_controls) {
                of_ambient_light = of_ambient_light || control.timing.mode == LIGHT_MODE_DAYLIGHT ||
                                   control.timing.mode == LIGHT_MODE_HOURS || !control.group.is_empty();
            }
            if (of_ambient_light && _pose_channels(item.value)) {
                _apply(item.value);
                _probes_capture(item.value);
            }
        }
    }

    SceneModelRenderingBackend::~SceneModelRenderingBackend() {
        Vector<RID> remaining;
        for (const KeyValue<RID, InstanceData> &item: instances) {
            remaining.push_back(item.key);
        }
        for (const RID &rid: remaining) {
            instance_free(rid);
        }
    }

    void SceneModelRenderingBackend::_bind_methods() {
        BIND_PROPERTY(SceneModelRenderingBackend, Variant::STRING, model_dir);
    }

    namespace {
        /* The extensions of a glTF file - a binary one and one of JSON */
        const char *const GLTF_BINARY_EXTENSION = "glb";
        const char *const GLTF_EXTENSION = "gltf";
    } // namespace

    /* A glTF file of no import of its own (a model of a folder outside the project, or of a pack) read
     * as a scene by GLTFDocument - its extensions registered with it (GltfLightUnits...) making its
     * nodes as an import does - and packed; kept by its path while it is used, as a loaded one is */
    Ref<Resource> SceneModelRenderingBackend::model_load(const String &p_name) {
        const String path = model_dir.is_empty() ? p_name : model_dir.path_join(p_name);
        ResourceLoader *loader = ResourceLoader::get_singleton();
        const String extension = path.get_extension().to_lower();
        if ((extension != GLTF_BINARY_EXTENSION && extension != GLTF_EXTENSION) ||
            loader->exists(path, "PackedScene")) {
            return loader->load(path, "PackedScene");
        }
        if (loader->has_cached(path)) {
            return loader->get_cached_ref(path);
        }
        Ref<GLTFDocument> document;
        document.instantiate();
        Ref<GLTFState> state;
        state.instantiate();
        ERR_FAIL_COND_V_MSG(
                document->append_from_file(path, state) != OK, Ref<Resource>(), "Cannot read the glTF " + path);
        Node *root = document->generate_scene(state);
        ERR_FAIL_NULL_V_MSG(root, Ref<Resource>(), "Cannot make a scene of the glTF " + path);
        Ref<PackedScene> scene;
        scene.instantiate();
        const Error packed = scene->pack(root);
        memdelete(root);
        ERR_FAIL_COND_V_MSG(packed != OK, Ref<Resource>(), "Cannot pack the scene of the glTF " + path);
        scene->take_over_path(path);
        return scene;
    }

    Variant SceneModelRenderingBackend::material_preload(
            const Ref<Resource> & /* p_model */, const String & /* p_data_path */,
            const PackedStringArray & /* p_skins */, const int /* p_max_texture_size */) {
        return Variant();
    }

    namespace {
        /* The metadata a glTF material keeps its extras in (GLTFDocument), and the key of them that
         * names its slot of replaceable textures - spelled as the models' format spells it */
        const char *const EXTRAS_META = "extras";
        /* The key of a node's extras naming its role, and the roles of a collision body's (the model
         * format's `<object>.collision.body` and `.interior`) */
        const char *const SEMANTIC_ID_KEY = "semantic_id";
        const char *const BODY_ROLE_SUFFIX = ".collision.body";
        const char *const INTERIOR_ROLE_SUFFIX = ".collision.interior";
        const char *const REPLACEABLE_TEXTURE_KEY = "replacable_texture";
        /* The keys of a node's extras turning it, or shifting it, by a channel, and the keys of what
         * they give (the model format's procedural motion) */
        const char *const ROTATION_CONTROL_KEY = "rotation_control";
        /* A node shown by a channel (the model format's visibility_control): its source, and the value
         * it is shown at, of none while the channel is true */
        const char *const VISIBILITY_CONTROL_KEY = "visibility_control";
        const char *const VISIBILITY_EQUALS_KEY = "equals";
        const char *const TRANSLATION_CONTROL_KEY = "translation_control";
        const char *const CONTROL_SOURCE_KEY = "source";
        const char *const CONTROL_AXIS_KEY = "axis";
        const char *const CONTROL_SCALE_KEY = "scale";
        const char *const CONTROL_OFFSET_KEY = "offset";
        const char *const CONTROL_DEFAULT_KEY = "default";
        const char *const CONTROL_LIMITS_KEY = "limits";
        const char *const CONTROL_TIME_KEY = "time";
        const char *const CONTROL_EASING_KEY = "easing";
        /* The key of a node's extras making it a part a player operates, and the keys of what it gives
         * (the model format's interaction), with the channel of its rotation_control or translation_control */
        const char *const INTERACTION_KEY = "interaction";
        const char *const INTERACTION_CAPTION_KEY = "caption";
        const char *const INTERACTION_STATES_KEY = "states";
        const char *const INTERACTION_SOURCE_KEY = "source";
        /* What operating it does and the part it does it to - names its vehicle defines */
        const char *const INTERACTION_OPERATION_KEY = "operation";
        const char *const INTERACTION_TARGET_KEY = "target";
        /* A part a player operates of no number of states given: open and closed */
        constexpr int64_t DEFAULT_INTERACTION_STATES = 2;
        /* The keys of a light's extras dimming it by a channel, and of a lens naming its light */
        const char *const LIGHT_CONTROL_KEY = "light_control";
        const char *const LIGHT_ID_KEY = "light_id";
        /* The key of a light's extras saying whether it has a glare - a lamp's: true of none */
        const char *const LIGHT_GLARE_KEY = "light_glare";
        /* The key of a lens's extras naming the state of its light its mesh is, and its values */
        const char *const LIGHT_STATE_KEY = "light_state";
        const char *const LIGHT_STATE_LIT = "on";
        const char *const LIGHT_STATE_UNLIT = "off";
        /* The keys of a light's or a lens's extras saying it is lit by the light of the surroundings, and
         * the light below which it is then, and the model format's value of none */
        /* A light's mode (the model format's light_mode, 4.6), its modes' names and parameters, and the
         * channel a placing changes a group's mode by */
        const char *const LIGHT_MODE_KEY = "light_mode";
        const char *const LIGHT_MODE_MANUAL_NAME = "manual";
        const char *const LIGHT_MODE_DAYLIGHT_NAME = "daylight";
        const char *const LIGHT_MODE_HOURS_NAME = "hours";
        const char *const LIGHT_MODE_BLINK_NAME = "blink";
        const char *const LIGHT_HOURS_KEY = "light_hours";
        const char *const LIGHT_BLINK_KEY = "light_blink";
        const char *const BLINK_PERIOD_KEY = "period";
        const char *const BLINK_RATIO_KEY = "ratio";
        const char *const LIGHT_MODE_CHANNEL_PREFIX = "light_mode.";
        /* The keys of a node's extras repeating it (the model format's repeat): its part - the start,
         * the middle repeated, the end after it - the middle's step [m] along its axis, and the count
         * the model draws of none set (instance_set_repeat_count()) */
        /* A clip's playback by a channel (4.9): its mode, of a position or a loop, its input range and
         * its speed of a loop; a channel of the world's clock by its name's start */
        const char *const PLAYBACK_KEY = "playback";
        const char *const PLAYBACK_MODE_KEY = "mode";
        const char *const PLAYBACK_LOOP = "loop";
        const char *const PLAYBACK_INPUT_KEY = "input";
        const char *const PLAYBACK_SPEED_KEY = "speed";
        const char *const CLOCK_CHANNEL_PREFIX = "clock.";
        const char *const REPEAT_KEY = "repeat";
        const char *const REPEAT_MIDDLE = "middle";
        const char *const REPEAT_END = "end";
        const char *const REPEAT_PITCH_KEY = "repeat_pitch";
        const char *const REPEAT_AXIS_KEY = "repeat_axis";
        const char *const REPEAT_COUNT_KEY = "repeat_count";
        /* its count follows the text of the display it shows (DynamicTextureServer) */
        const char *const REPEAT_FIT_KEY = "repeat_fit";
        const char *const DEFAULT_REPEAT_AXIS = "+X";
        constexpr int64_t DEFAULT_REPEAT_COUNT = 1;
        /* A repeat axis: its sign and its letter */
        constexpr int AXIS_TEXT_LENGTH = 2;
        const char *const LIGHT_THRESHOLD_KEY = "light_threshold";
        /* The glare shader's instance uniforms: its lamp's colour, the cosine of its spot's edge and
         * its level (light_glare.gdshader) */
        const char *const GLARE_COLOR_PARAMETER = "light_color";
        const char *const GLARE_COS_OUTER_PARAMETER = "cos_outer";
        const char *const GLARE_LEVEL_PARAMETER = "glare_level";
        /* An axis written as its three components, limits and a range as their two */
        constexpr int64_t AXIS_COMPONENTS = 3;
        constexpr int64_t LIMITS_BOUNDS = 2;
        constexpr int64_t RANGE_VALUES = 2;
        /* The keys of a reflection probe's extras (the format's reflection_probe) and its update's value
         * of always */
        const char *const REFLECTION_PROBE_KEY = "reflection_probe";
        const char *const PROBE_SIZE_KEY = "size";
        const char *const PROBE_INTERIOR_KEY = "interior";
        const char *const PROBE_BOX_PROJECTION_KEY = "box_projection";
        const char *const PROBE_UPDATE_KEY = "update";
        const char *const PROBE_UPDATE_ALWAYS = "always";
        constexpr int64_t SIZE_COMPONENTS = 3;
        /* An interior's probes meet at its walls, each up to its box's side: no fading between them,
         * which would darken the wall they meet at; Godot's 1 m for any other probe. An interior's
         * probe gives reflections alone, no ambient light: of its capture a ceiling would take the
         * lit floor's and the floor the dark ceiling's */
        constexpr float INTERIOR_PROBE_BLEND_DISTANCE = 0.0F;
        constexpr float PROBE_BLEND_DISTANCE = 1.0F;
        /* The keys of an emitter's extras (the format's smoke_source) */
        const char *const SMOKE_SOURCE_KEY = "smoke_source";
        /* A sound's control by a channel (the model format's sound_control) and how it plays it */
        const char *const SOUND_CONTROL_KEY = "sound_control";
        const char *const SOUND_PLAY_KEY = "play";
        const char *const SMOKE_RATE_KEY = "rate";
        const char *const SMOKE_MAX_PARTICLES_KEY = "max_particles";
        const char *const SMOKE_LIFETIME_KEY = "lifetime";
        const char *const SMOKE_SPEED_KEY = "speed";
        const char *const SMOKE_CONE_ANGLE_KEY = "cone_angle";
        const char *const SMOKE_SIZE_KEY = "size";
        const char *const SMOKE_GROWTH_KEY = "growth";
        const char *const SMOKE_ACCELERATION_KEY = "acceleration";
        const char *const SMOKE_DRAG_KEY = "drag";
        const char *const SMOKE_INHERIT_VELOCITY_KEY = "inherit_velocity";
        const char *const SMOKE_MATERIAL_KEY = "material";

        /* The textures of a slot (ModelRenderingServer.instance_set_replaceable_textures()) */
        const char *const BASE_COLOR_TEXTURE = "base_color";
        const char *const ORM_TEXTURE = "orm";
        const char *const NORMAL_TEXTURE = "normal";
    } // namespace

    /* The particles of an emitter as the format describes them (smoke_source): its rate, its
     * particles' lifetime, speed, size and growth of their ranges, the cone they leave in (its
     * half-angle [rad]), their acceleration, drag and the share of the emitter's velocity they take */
    static Ref<SmokeSource> smoke_source_of(const Dictionary &p_smoke) {
        Ref<SmokeSource> source;
        source.instantiate();
        const auto range = [&p_smoke](const char *p_key, double &p_r_min, double &p_r_max) {
            const Array values = p_smoke.get(p_key, Array());
            if (values.size() == RANGE_VALUES) {
                p_r_min = values[0];
                p_r_max = values[1];
            }
        };
        double low = 0.0;
        double high = 0.0;
        source->set_spawn_rate(p_smoke.get(SMOKE_RATE_KEY, 0.0));
        source->set_max_particles(p_smoke.get(SMOKE_MAX_PARTICLES_KEY, 0));
        range(SMOKE_LIFETIME_KEY, low, high);
        source->set_particle_lifetime_min(low);
        source->set_particle_lifetime_max(high);
        low = high = 0.0;
        range(SMOKE_SPEED_KEY, low, high);
        source->set_velocity_min(low);
        source->set_velocity_max(high);
        low = high = 0.0;
        range(SMOKE_SIZE_KEY, low, high);
        source->set_size_min(low);
        source->set_size_max(high);
        source->set_inclination_max(Math::rad_to_deg(static_cast<double>(p_smoke.get(SMOKE_CONE_ANGLE_KEY, 0.0))));
        source->set_size_step(p_smoke.get(SMOKE_GROWTH_KEY, 0.0));
        const Array acceleration = p_smoke.get(SMOKE_ACCELERATION_KEY, Array());
        if (acceleration.size() == AXIS_COMPONENTS) {
            source->set_acceleration(Vector3(acceleration[0], acceleration[1], acceleration[2]));
        }
        source->set_drag(p_smoke.get(SMOKE_DRAG_KEY, 0.0));
        source->set_inherit_velocity(p_smoke.get(SMOKE_INHERIT_VELOCITY_KEY, 0.0));
        return source;
    }

    /// The model's nodes read off a scene made of it and freed at once: its meshes with the nodes
    /// above them, and every node's own transform by its path from the root; what was set of its
    /// parts before - a streamed placement's, read when built - by their paths from now on
    void SceneModelRenderingBackend::_read_model(InstanceData &p_instance) {
        p_instance.meshes.clear();
        p_instance.shapes.clear();
        p_instance.part_controls.clear();
        p_instance.light_controls.clear();
        p_instance.probe_controls.clear();
        p_instance.lens_controls.clear();
        p_instance.emitter_controls.clear();
        p_instance.sound_controls.clear();
        p_instance.lens_states.clear();
        p_instance.part_local_transforms.clear();
        p_instance.part_model_transforms.clear();
        p_instance.part_model_hidden.clear();
        p_instance.visibility_controls.clear();
        p_instance.channel_visible.clear();
        p_instance.part_paths.clear();
        p_instance.interactive_parts.clear();
        p_instance.repeat = RepeatControl();
        p_instance.clip_controls.clear();
        p_instance.clock_rate = ModelRenderingServer::CLOCK_RATE_NONE;
        if (p_instance.model.is_null()) {
            return;
        }
        Node *root = p_instance.model->instantiate();
        ERR_FAIL_NULL(root);
        for (int index = 0; index < root->get_child_count(); ++index) {
            _read_node(root->get_child(index), Vector<StringName>(), Vector<Transform3D>(), p_instance);
        }
        _light_groups_resolve(root, p_instance);
        _read_clips(root, p_instance);
        // a lens takes the channel of the light it names, read by now (_read_node() keeps the name) - a
        // part of a channel of its own (its light_control) that channel, a light of the model or none
        Vector<LensControl> lenses;
        for (const LensControl &lens: p_instance.lens_controls) {
            const Node *lens_node = root->get_node_or_null(NodePath(String(lens.part)));
            const Dictionary own = lens_node != nullptr && lens_node->has_meta(EXTRAS_META)
                                           ? Dictionary(lens_node->get_meta(EXTRAS_META))
                                           : Dictionary();
            const Variant own_control = own.get(LIGHT_CONTROL_KEY, Variant());
            if (Object::cast_to<Light3D>(lens_node) == nullptr && own_control.get_type() == Variant::DICTIONARY &&
                !String(Dictionary(own_control).get(CONTROL_SOURCE_KEY, String())).is_empty()) {
                const Dictionary control = own_control;
                lenses.push_back(
                        LensControl{
                                lens.part,
                                String(control.get(CONTROL_SOURCE_KEY, String())),
                                control.get(CONTROL_DEFAULT_KEY, 0.0),
                                lens.state,
                                lens.timing,
                        });
                if (lens.state != LIGHT_STATE_ANY) {
                    p_instance.lens_states[lens.part] = lens.state;
                }
                continue;
            }
            bool of_light = false;
            for (const LightControl &light: p_instance.light_controls) {
                const Node *light_node = root->get_node_or_null(NodePath(String(light.part)));
                // a light of no channel lends none: the lens of its group lit as the group is (below)
                if (light_node == nullptr || light.source.is_empty()) {
                    continue;
                }
                const Dictionary extras = light_node->has_meta(EXTRAS_META)
                                                  ? Dictionary(light_node->get_meta(EXTRAS_META))
                                                  : Dictionary();
                // the light its lens names: by its node's name, its semantic_id, or the light_id both share
                const StringName semantic_id = String(extras.get(SEMANTIC_ID_KEY, String()));
                const StringName light_id = String(extras.get(LIGHT_ID_KEY, String()));
                if (lens.source == light_node->get_name() || lens.source == semantic_id || lens.source == light_id) {
                    lenses.push_back(
                            LensControl{lens.part, light.source, light.default_value, lens.state, light.timing});
                    if (lens.state != LIGHT_STATE_ANY) {
                        p_instance.lens_states[lens.part] = lens.state;
                    }
                    of_light = true;
                }
            }
            // a lens of no channel lit in its mode, or its group's (_light_groups_resolve()); of the manual
            // one always
            if (!of_light) {
                lenses.push_back(LensControl{lens.part, StringName(), 1.0, lens.state, lens.timing});
                if (lens.state != LIGHT_STATE_ANY) {
                    p_instance.lens_states[lens.part] = lens.state;
                }
            }
        }
        // each lens of its group, as its layer names it
        HashMap<StringName, StringName> groups;
        for (const LensControl &lens: p_instance.lens_controls) {
            groups[lens.part] = lens.source;
        }
        for (LensControl &lens: lenses) {
            if (const StringName *group = groups.getptr(lens.part); group != nullptr) {
                lens.group = *group;
            }
        }
        p_instance.lens_controls = lenses;
        memdelete(root);
        Dictionary poses;
        for (const Variant &part: p_instance.part_poses.keys()) {
            poses[_part_path(p_instance, part)] = p_instance.part_poses[part];
        }
        p_instance.part_poses = poses;
        HashMap<StringName, bool> visible;
        for (const KeyValue<StringName, bool> &part: p_instance.part_visible) {
            visible[_part_path(p_instance, part.key)] = part.value;
        }
        p_instance.part_visible = visible;
        HashMap<StringName, Ref<Material>> materials;
        for (const KeyValue<StringName, Ref<Material>> &part: p_instance.part_materials) {
            materials[_part_path(p_instance, part.key)] = part.value;
        }
        p_instance.part_materials = materials;
        HashMap<StringName, float> emission;
        for (const KeyValue<StringName, float> &part: p_instance.part_emission) {
            emission[_part_path(p_instance, part.key)] = part.value;
        }
        p_instance.part_emission = emission;
        _replace_materials(p_instance);
        _pose_channels(p_instance);
    }


    /// Each material of the model's meshes of a slot the replaceable textures have, copied with the
    /// slot's textures: the base colour - its glow's too, of a material glowing of its base colour's
    /// texture or of none (a lamp's glass, a lit interior of the livery's colours); occlusion,
    /// roughness and metalness of one texture's red, green and blue; the normal map - none while
    /// there are none
    void SceneModelRenderingBackend::_replace_materials(InstanceData &p_instance) {
        p_instance.replaced_materials.clear();
        if (p_instance.replaceable_textures.is_empty()) {
            return;
        }
        for (const MeshPart &mesh: p_instance.meshes) {
            for (int surface = 0; surface < mesh.mesh->get_surface_count(); ++surface) {
                const Ref<Material> painted = _get_painting_material(p_instance, mesh, surface);
                const Ref<BaseMaterial3D> own = painted.is_valid() ? painted : mesh.mesh->surface_get_material(surface);
                if (own.is_null() || p_instance.replaced_materials.has(own->get_rid()) || !own->has_meta(EXTRAS_META)) {
                    continue;
                }
                const Dictionary extras = own->get_meta(EXTRAS_META);
                const Variant slot = extras.get(REPLACEABLE_TEXTURE_KEY, Variant());
                if (slot.get_type() == Variant::NIL || !p_instance.replaceable_textures.has(StringName(slot))) {
                    continue;
                }
                const Dictionary textures = p_instance.replaceable_textures[StringName(slot)];
                Ref<BaseMaterial3D> replaced = own->duplicate();
                const Ref<Texture2D> base_color = textures.get(BASE_COLOR_TEXTURE, Variant());
                if (base_color.is_valid()) {
                    const Ref<Texture2D> glow = own->get_texture(BaseMaterial3D::TEXTURE_EMISSION);
                    if (own->get_feature(BaseMaterial3D::FEATURE_EMISSION) &&
                        (glow.is_null() || glow == own->get_texture(BaseMaterial3D::TEXTURE_ALBEDO))) {
                        replaced->set_texture(BaseMaterial3D::TEXTURE_EMISSION, base_color);
                    }
                    replaced->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, base_color);
                }
                const Ref<Texture2D> orm = textures.get(ORM_TEXTURE, Variant());
                if (orm.is_valid()) {
                    replaced->set_feature(BaseMaterial3D::FEATURE_AMBIENT_OCCLUSION, true);
                    replaced->set_texture(BaseMaterial3D::TEXTURE_AMBIENT_OCCLUSION, orm);
                    replaced->set_ao_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_RED);
                    replaced->set_texture(BaseMaterial3D::TEXTURE_ROUGHNESS, orm);
                    replaced->set_roughness_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_GREEN);
                    replaced->set_texture(BaseMaterial3D::TEXTURE_METALLIC, orm);
                    replaced->set_metallic_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_BLUE);
                }
                const Ref<Texture2D> normal = textures.get(NORMAL_TEXTURE, Variant());
                if (normal.is_valid()) {
                    replaced->set_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING, true);
                    replaced->set_texture(BaseMaterial3D::TEXTURE_NORMAL, normal);
                }
                p_instance.replaced_materials[own->get_rid()] = replaced;
            }
        }
    }

    /// A part as the model's nodes are kept: its path from the root, of a name no other node has
    /// too; as it is given for any other (a path, a name of more nodes, one of no model read yet)
    StringName SceneModelRenderingBackend::_part_path(const InstanceData &p_instance, const StringName &p_part) {
        const StringName *path = p_instance.part_paths.getptr(p_part);
        return path != nullptr && !path->is_empty() ? *path : p_part;
    }

    void SceneModelRenderingBackend::_read_node(
            const Node *p_node, const Vector<StringName> &p_names, const Vector<Transform3D> &p_transforms,
            InstanceData &p_instance) {
        const Node3D *spatial = Object::cast_to<Node3D>(p_node);
        Vector<StringName> names = p_names;
        Vector<Transform3D> transforms = p_transforms;
        if (spatial != nullptr) {
            const StringName name = p_node->get_name();
            const StringName path =
                    p_names.is_empty() ? name : StringName(String(p_names[p_names.size() - 1]).path_join(name));
            names.push_back(path);
            transforms.push_back(spatial->get_transform());
            Transform3D model_transform;
            for (const Transform3D &transform: transforms) {
                model_transform = model_transform * transform;
            }
            p_instance.part_local_transforms[path] = spatial->get_transform();
            p_instance.part_model_transforms[path] = model_transform;
            if (!spatial->is_visible()) {
                p_instance.part_model_hidden.insert(path);
            }
            // a name of more nodes names none of them
            p_instance.part_paths[name] = p_instance.part_paths.has(name) ? StringName() : path;
            const Dictionary extras =
                    p_node->has_meta(EXTRAS_META) ? Dictionary(p_node->get_meta(EXTRAS_META)) : Dictionary();
            // a part named by its semantic_id as well, as the model format addresses it
            const StringName semantic_id = String(extras.get(SEMANTIC_ID_KEY, String()));
            if (!semantic_id.is_empty()) {
                p_instance.part_paths[semantic_id] = p_instance.part_paths.has(semantic_id) ? StringName() : path;
            }
            // a part repeated: the middle's step along its axis of the model's frame, the end after it
            const String repeat = extras.get(REPEAT_KEY, String());
            if (repeat == REPEAT_MIDDLE) {
                const String axis = String(extras.get(REPEAT_AXIS_KEY, DEFAULT_REPEAT_AXIS)).to_upper();
                Vector3 direction;
                if (axis.length() == AXIS_TEXT_LENGTH && String("XYZ").contains(axis.substr(1))) {
                    direction[static_cast<int>(String("XYZ").find(axis.substr(1)))] =
                            axis.begins_with("-") ? -1.0 : 1.0;
                }
                p_instance.repeat.middle = path;
                p_instance.repeat.step = direction * static_cast<real_t>(double(extras.get(REPEAT_PITCH_KEY, 0.0)));
                p_instance.repeat.count = MAX(int64_t(extras.get(REPEAT_COUNT_KEY, DEFAULT_REPEAT_COUNT)), 1);
                p_instance.repeat.fit = bool(extras.get(REPEAT_FIT_KEY, false));
            } else if (repeat == REPEAT_END) {
                p_instance.repeat.end = path;
            }
            // a node turned, or else shifted, by a channel (the model format's rotation_control and
            // translation_control): of a source and an axis; its rotation set
            // (instance_set_part_rotation_control()) - by its name, its path or its semantic_id - in
            // place of its model's
            Variant control_data = extras.get(ROTATION_CONTROL_KEY, Variant());
            for (const StringName &key: {name, path, semantic_id}) {
                if (!key.is_empty() && p_instance.rotation_overrides.has(key)) {
                    control_data = p_instance.rotation_overrides[key];
                }
            }
            PartControl control;
            if (control_data.get_type() != Variant::DICTIONARY) {
                control_data = extras.get(TRANSLATION_CONTROL_KEY, Variant());
                control.translation = true;
            }
            StringName control_source;
            if (control_data.get_type() == Variant::DICTIONARY && _part_control_read(control_data, control)) {
                control.part = path;
                control_source = control.source;
                p_instance.part_controls.push_back(control);
            }
            // a node shown or hidden by a channel (the model format's visibility_control)
            const Variant visibility_data = extras.get(VISIBILITY_CONTROL_KEY, Variant());
            if (visibility_data.get_type() == Variant::DICTIONARY) {
                const Dictionary visibility = visibility_data;
                const String source = visibility.get(CONTROL_SOURCE_KEY, String());
                if (!source.is_empty()) {
                    p_instance.visibility_controls.push_back(
                            VisibilityControl{
                                    path,
                                    source,
                                    visibility.has(VISIBILITY_EQUALS_KEY),
                                    visibility.get(VISIBILITY_EQUALS_KEY, Variant()),
                            });
                }
            }
            // a part a player operates: by its semantic_id, as the model format addresses it, else its
            // path; its channel its control's
            _interaction_read(
                    extras, control_source, control.default_value, semantic_id.is_empty() ? path : semantic_id,
                    p_instance);
            // a light: dimmed by a channel, lit with its group (its channel once all the lights and
            // the layers are read), or always lit
            const Light3D *light = Object::cast_to<Light3D>(p_node);
            if (light != nullptr) {
                const Variant light_data = extras.get(LIGHT_CONTROL_KEY, Variant());
                const Dictionary control =
                        light_data.get_type() == Variant::DICTIONARY ? Dictionary(light_data) : Dictionary();
                const String source = control.get(CONTROL_SOURCE_KEY, String());
                const SpotLight3D *spot = Object::cast_to<SpotLight3D>(p_node);
                LightControl light_control{
                        path,
                        source,
                        source.is_empty() ? 1.0 : double(control.get(CONTROL_DEFAULT_KEY, 0.0)),
                        static_cast<float>(light->get_param(Light3D::PARAM_ENERGY)),
                        names,
                        transforms,
                        light->get_color(),
                        spot != nullptr ? static_cast<float>(Math::cos(
                                                  Math::deg_to_rad(spot->get_param(Light3D::PARAM_SPOT_ANGLE))))
                                        : -1.0F,
                        extras.get(LIGHT_GLARE_KEY, true),
                };
                light_control.group = String(extras.get(LIGHT_ID_KEY, String()));
                light_control.timing = _timing_of(extras);
                // what draws it optimized, as its node is
                const AreaLight3D *area = Object::cast_to<AreaLight3D>(p_node);
                if (spot != nullptr) {
                    light_control.type = RenderingServer::LIGHT_SPOT;
                } else if (area != nullptr) {
                    light_control.type = RenderingServer::LIGHT_AREA;
                    light_control.area_size = area->get_area_size();
                    light_control.area_normalize_energy = area->is_area_normalizing_energy();
                } else if (Object::cast_to<OmniLight3D>(p_node) == nullptr) {
                    light_control.type = RenderingServer::LIGHT_DIRECTIONAL;
                }
                for (int param = 0; param < Light3D::PARAM_MAX; ++param) {
                    light_control.params.push_back(
                            static_cast<float>(light->get_param(static_cast<Light3D::Param>(param))));
                }
                light_control.shadow = light->has_shadow();
                p_instance.light_controls.push_back(light_control);
            }
            // a reflection probe (the format's reflection_probe), its box about the node
            const Variant probe_data = extras.get(REFLECTION_PROBE_KEY, Variant());
            if (probe_data.get_type() == Variant::DICTIONARY) {
                const Dictionary probe = probe_data;
                const Array size = probe.get(PROBE_SIZE_KEY, Array());
                if (size.size() == SIZE_COMPONENTS) {
                    p_instance.probe_controls.push_back(
                            ProbeControl{
                                    path,
                                    names,
                                    transforms,
                                    Vector3(size[0], size[1], size[2]),
                                    probe.get(PROBE_INTERIOR_KEY, true),
                                    probe.get(PROBE_BOX_PROJECTION_KEY, true),
                                    String(probe.get(PROBE_UPDATE_KEY, String())) == PROBE_UPDATE_ALWAYS,
                            });
                }
            }
            // a node's sounds (its KHR_audio_emitter, GltfAudioEmitters), of its channel (the format's
            // sound_control); of none never played by the model, its player's own to play
            const Variant sound_data = extras.get(SOUND_CONTROL_KEY, Variant());
            if (sound_data.get_type() == Variant::DICTIONARY || p_node->has_meta(GltfAudioEmitters::SOUNDS_META)) {
                const Dictionary sound =
                        sound_data.get_type() == Variant::DICTIONARY ? Dictionary(sound_data) : Dictionary();
                SoundControl control{
                        path,
                        String(sound.get(CONTROL_SOURCE_KEY, String())),
                        sound.get(CONTROL_DEFAULT_KEY, 1.0),
                        sound.is_empty() ? String() : String(sound.get(SOUND_PLAY_KEY, String(PLAY_NONZERO))),
                };
                control.sounds = p_node->get_meta(GltfAudioEmitters::SOUNDS_META, Array());
                control.path_names = names;
                control.path_transforms = transforms;
                p_instance.sound_controls.push_back(control);
            }
            // an emitter of particles (the format's smoke_source), of its channel or always on
            const Variant smoke_data = extras.get(SMOKE_SOURCE_KEY, Variant());
            if (smoke_data.get_type() == Variant::DICTIONARY) {
                const Dictionary smoke = smoke_data;
                const Ref<SmokeSource> source = smoke_source_of(smoke);
                p_instance.emitter_controls.push_back(
                        EmitterControl{
                                names, transforms, source, String(smoke.get(SMOKE_MATERIAL_KEY, String())),
                                String(smoke.get(CONTROL_SOURCE_KEY, String())), smoke.get(CONTROL_DEFAULT_KEY, 1.0)});
            }
            // a light layer (a lens): a mesh's node of a light_id, not a light's
            const String light_id = light == nullptr ? String(extras.get(LIGHT_ID_KEY, String())) : String();
            if (!light_id.is_empty()) {
                const String state = extras.get(LIGHT_STATE_KEY, String());
                LightState lens_state = LIGHT_STATE_ANY;
                if (state == LIGHT_STATE_LIT) {
                    lens_state = LIGHT_STATE_ON;
                } else if (state == LIGHT_STATE_UNLIT) {
                    lens_state = LIGHT_STATE_OFF;
                }
                p_instance.lens_controls.push_back(
                        LensControl{
                                path,
                                light_id,
                                0.0,
                                lens_state,
                                _timing_of(extras),
                        });
            }
        }
        const MeshInstance3D *mesh_instance = Object::cast_to<MeshInstance3D>(p_node);
        if (mesh_instance != nullptr && mesh_instance->get_mesh().is_valid()) {
            p_instance.meshes.push_back(
                    MeshPart{
                            mesh_instance->get_mesh(),
                            names,
                            transforms,
                            mesh_instance->get_visibility_range_begin(),
                            mesh_instance->get_visibility_range_end(),
                            mesh_instance->get_visibility_range_begin_margin(),
                            mesh_instance->get_visibility_range_end_margin(),
                            static_cast<RenderingServer::VisibilityRangeFadeMode>(
                                    mesh_instance->get_visibility_range_fade_mode()),
                            mesh_instance->get_custom_aabb(),
                            mesh_instance->get_visibility_parent().is_empty()
                                    ? StringName()
                                    : StringName(String(names[names.size() - 1])
                                                         .path_join(String(mesh_instance->get_visibility_parent()))
                                                         .simplify_path()),
                            mesh_instance->get_meta(GltfMaterialsVariants::VARIANTS_META, Dictionary()),
                    });
        }
        // a collision shape of a body of a role: on its role's layer (the model format's collisions)
        const CollisionShape3D *shape = Object::cast_to<CollisionShape3D>(p_node);
        const CollisionObject3D *body =
                shape != nullptr ? Object::cast_to<CollisionObject3D>(p_node->get_parent()) : nullptr;
        if (body != nullptr && shape->get_shape().is_valid() && body->has_meta(EXTRAS_META)) {
            const Dictionary extras = body->get_meta(EXTRAS_META);
            const String role = extras.get(SEMANTIC_ID_KEY, String());
            const char *setting = nullptr;
            if (role.ends_with(BODY_ROLE_SUFFIX)) {
                setting = ModelRenderingServer::BODY_LAYER_SETTING;
            } else if (role.ends_with(INTERIOR_ROLE_SUFFIX)) {
                setting = ModelRenderingServer::INTERIOR_LAYER_SETTING;
            }
            if (setting != nullptr) {
                const uint32_t layer = ProjectSettings::get_singleton()->get_setting(setting);
                p_instance.shapes.push_back(ShapePart{shape->get_shape(), names, transforms, layer});
            }
        }
        for (int index = 0; index < p_node->get_child_count(); ++index) {
            _read_node(p_node->get_child(index), names, transforms, p_instance);
        }
    }

    SceneModelRenderingBackend::LightTiming SceneModelRenderingBackend::_timing_of(const Dictionary &p_extras) {
        LightTiming timing;
        timing.declared = p_extras.has(LIGHT_MODE_KEY);
        timing.mode = _mode_of(p_extras.get(LIGHT_MODE_KEY, Variant()), LIGHT_MODE_MANUAL);
        timing.threshold = p_extras.get(LIGHT_THRESHOLD_KEY, DEFAULT_LIGHT_THRESHOLD);
        const Array hours = p_extras.get(LIGHT_HOURS_KEY, Array());
        if (hours.size() == RANGE_VALUES) {
            timing.hours_from = hours[0];
            timing.hours_to = hours[1];
        }
        const Dictionary blink = p_extras.get(LIGHT_BLINK_KEY, Dictionary());
        timing.blink_period = MAX(double(blink.get(BLINK_PERIOD_KEY, DEFAULT_BLINK_PERIOD)), CMP_EPSILON);
        timing.blink_ratio = CLAMP(double(blink.get(BLINK_RATIO_KEY, DEFAULT_BLINK_RATIO)), 0.0, 1.0);
        return timing;
    }

    SceneModelRenderingBackend::LightMode
    SceneModelRenderingBackend::_mode_of(const Variant &p_name, const LightMode p_default) {
        const String name = p_name.get_type() == Variant::STRING || p_name.get_type() == Variant::STRING_NAME
                                    ? String(p_name)
                                    : String();
        if (name == LIGHT_MODE_MANUAL_NAME) {
            return LIGHT_MODE_MANUAL;
        }
        if (name == LIGHT_MODE_DAYLIGHT_NAME) {
            return LIGHT_MODE_DAYLIGHT;
        }
        if (name == LIGHT_MODE_HOURS_NAME) {
            return LIGHT_MODE_HOURS;
        }
        if (name == LIGHT_MODE_BLINK_NAME) {
            return LIGHT_MODE_BLINK;
        }
        return p_default;
    }

    float SceneModelRenderingBackend::_timed_level(
            const InstanceData &p_instance, const LightTiming &p_timing, const StringName &p_group,
            const float p_manual) {
        const LightMode mode =
                p_group.is_empty()
                        ? p_timing.mode
                        : _mode_of(
                                  _channel_value(
                                          p_instance, String(LIGHT_MODE_CHANNEL_PREFIX) + String(p_group), Variant()),
                                  p_timing.mode);
        const SimulationServer *simulation = SimulationServer::get_instance();
        const bool dark = simulation->get_light_level() < p_timing.threshold;
        switch (mode) {
            case LIGHT_MODE_DAYLIGHT:
                return dark ? 1.0F : 0.0F;
            case LIGHT_MODE_HOURS: {
                // within its hours, past midnight too of a range ending before it starts
                const double hour = simulation->get_time_of_day();
                const bool within = p_timing.hours_from <= p_timing.hours_to
                                            ? hour >= p_timing.hours_from && hour < p_timing.hours_to
                                            : hour >= p_timing.hours_from || hour < p_timing.hours_to;
                return dark && within ? 1.0F : 0.0F;
            }
            case LIGHT_MODE_BLINK:
                return Math::fmod(simulation->simulation_get_time(), p_timing.blink_period) <
                                       p_timing.blink_period * p_timing.blink_ratio
                               ? 1.0F
                               : 0.0F;
            case LIGHT_MODE_MANUAL:
                break;
        }
        return p_manual;
    }

    float SceneModelRenderingBackend::_forced_level(
            const InstanceData &p_instance, const StringName &p_group, const StringName &p_part, const float p_level) {
        const Variant by_part = p_instance.lights_state.get(String(p_part), Variant());
        const Variant by_group =
                p_group.is_empty() ? Variant() : p_instance.lights_state.get(String(p_group), Variant());
        const Variant forced = by_part.get_type() == Variant::BOOL ? by_part : by_group;
        if (forced.get_type() != Variant::BOOL) {
            return p_level;
        }
        return bool(forced) ? 1.0F : 0.0F;
    }

    void SceneModelRenderingBackend::_light_groups_resolve(Node *p_root, InstanceData &p_instance) {
        struct GroupChannel {
                StringName source;
                double default_value = 0.0;
        };
        HashMap<StringName, GroupChannel> channels;
        // each group's mode, as a light or a lens of it gives it first (light_mode)
        HashMap<StringName, LightTiming> timings;
        for (const LightControl &light: p_instance.light_controls) {
            if (!light.group.is_empty() && !light.source.is_empty() && !channels.has(light.group)) {
                channels[light.group] = GroupChannel{light.source, light.default_value};
            }
            if (!light.group.is_empty() && light.timing.declared && !timings.has(light.group)) {
                timings[light.group] = light.timing;
            }
        }
        // a layer's light_id is its lens's name of its light until the lenses are resolved (_read_model())
        for (const LensControl &lens: p_instance.lens_controls) {
            const Node *node = p_root->get_node_or_null(NodePath(String(lens.part)));
            const Dictionary own = node != nullptr && node->has_meta(EXTRAS_META)
                                           ? Dictionary(node->get_meta(EXTRAS_META))
                                           : Dictionary();
            const Variant own_control = own.get(LIGHT_CONTROL_KEY, Variant());
            const String source = own_control.get_type() == Variant::DICTIONARY
                                          ? String(Dictionary(own_control).get(CONTROL_SOURCE_KEY, String()))
                                          : String();
            if (!source.is_empty() && !channels.has(lens.source)) {
                channels[lens.source] = GroupChannel{source, Dictionary(own_control).get(CONTROL_DEFAULT_KEY, 0.0)};
            }
            if (lens.timing.declared && !timings.has(lens.source)) {
                timings[lens.source] = lens.timing;
            }
        }
        // a light of a group and no channel of its own: of the group's channel, in its mode of none of its own
        for (LightControl &light: p_instance.light_controls) {
            if (light.group.is_empty()) {
                continue;
            }
            if (const GroupChannel *channel = channels.getptr(light.group);
                light.source.is_empty() && channel != nullptr) {
                light.source = channel->source;
                light.default_value = channel->default_value;
            }
            if (const LightTiming *timing = timings.getptr(light.group); !light.timing.declared && timing != nullptr) {
                light.timing = *timing;
            }
        }
        // a lens of its group's mode of none of its own
        for (LensControl &lens: p_instance.lens_controls) {
            if (const LightTiming *timing = timings.getptr(lens.source); !lens.timing.declared && timing != nullptr) {
                lens.timing = *timing;
            }
        }
    }

    /// The nodes the channels turn posed of their values (instance_set_channels()), or of their
    /// defaults - a turn reduced to a full one - and the lights and the lenses they dim at their
    /// levels; whether a light's or a lens's level changed
    bool SceneModelRenderingBackend::_pose_channels(InstanceData &p_instance) {
        HashMap<StringName, float> light_levels;
        for (const LightControl &control: p_instance.light_controls) {
            const auto level = static_cast<float>(
                    MAX(0.0, static_cast<double>(_channel_value(p_instance, control.source, control.default_value))));
            light_levels[control.part] = _forced_level(
                    p_instance, control.group, control.part,
                    _timed_level(p_instance, control.timing, control.group, level));
        }
        HashMap<StringName, float> lens_levels;
        for (const LensControl &control: p_instance.lens_controls) {
            const auto level = static_cast<float>(
                    MAX(0.0, static_cast<double>(_channel_value(p_instance, control.source, control.default_value))));
            lens_levels[control.part] = _forced_level(
                    p_instance, control.group, control.part,
                    _timed_level(p_instance, control.timing, control.group, level));
        }
        bool lit_changed = light_levels.size() != p_instance.light_levels.size() ||
                           lens_levels.size() != p_instance.lens_levels.size();
        for (const KeyValue<StringName, float> &level: light_levels) {
            const float *was = p_instance.light_levels.getptr(level.key);
            lit_changed = lit_changed || was == nullptr || *was != level.value;
        }
        for (const KeyValue<StringName, float> &level: lens_levels) {
            const float *was = p_instance.lens_levels.getptr(level.key);
            lit_changed = lit_changed || was == nullptr || *was != level.value;
        }
        p_instance.light_levels = light_levels;
        p_instance.lens_levels = lens_levels;
        // each node a channel shows or hides of its value, as the model has it till it has one
        HashMap<StringName, bool> channel_visible;
        for (const VisibilityControl &control: p_instance.visibility_controls) {
            const Variant value = _channel_value(p_instance, control.source, Variant());
            if (value.get_type() != Variant::NIL) {
                channel_visible[control.part] = control.has_equals ? value == control.equals : bool(value);
            }
        }
        lit_changed = lit_changed || channel_visible.size() != p_instance.channel_visible.size();
        for (const KeyValue<StringName, bool> &shown: channel_visible) {
            const bool *was = p_instance.channel_visible.getptr(shown.key);
            lit_changed = lit_changed || was == nullptr || *was != shown.value;
        }
        p_instance.channel_visible = channel_visible;
        // each group's level: the most lit of its lights and lenses
        p_instance.group_levels.clear();
        const auto group_level_set = [&p_instance](const StringName &p_group, float p_level) {
            if (p_group.is_empty()) {
                return;
            }
            const StringName channel = String(LIGHT_CHANNEL_PREFIX) + String(p_group);
            const float *was = p_instance.group_levels.getptr(channel);
            p_instance.group_levels[channel] = was != nullptr ? MAX(*was, p_level) : p_level;
        };
        for (const LightControl &control: p_instance.light_controls) {
            group_level_set(control.group, light_levels[control.part]);
        }
        for (const LensControl &control: p_instance.lens_controls) {
            group_level_set(control.group, lens_levels[control.part]);
        }
        p_instance.channel_poses.clear();
        for (const PartControl &control: p_instance.part_controls) {
            // where it stands on its way to its channel's value (ModelRenderingServer), else the value
            const double *level = p_instance.part_levels.getptr(control.part);
            const double value = level != nullptr
                                         ? *level
                                         : double(_channel_value(p_instance, control.source, control.default_value));
            double amount = (value * control.scale) + control.offset;
            if (control.limited) {
                amount = Math::clamp(amount, control.limit_min, control.limit_max);
            }
            p_instance.channel_poses[control.part] =
                    control.translation
                            ? Transform3D(Basis(), control.axis * static_cast<real_t>(amount))
                            : Transform3D(Basis(control.axis, static_cast<real_t>(Math::fmod(amount, Math::TAU))));
        }
        // each clip's parts where its time puts them: of the channel's value within its input, or looping
        // while the channel is true by the simulation's time - each part's transform in place of its own
        for (const ClipControl &clip: p_instance.clip_controls) {
            const double value = _channel_value(p_instance, clip.source, clip.default_value);
            const double span = clip.time_to - clip.time_from;
            double time = clip.time_from;
            if (clip.loop) {
                const SimulationServer *simulation = SimulationServer::get_instance();
                if (value != 0.0 && span > 0.0 && simulation != nullptr) {
                    time += Math::fmod(simulation->simulation_get_time() * clip.speed, span);
                }
            } else if (clip.input_to > clip.input_from) {
                const double input = Math::clamp(value, clip.input_from, clip.input_to);
                time += span * (input - clip.input_from) / (clip.input_to - clip.input_from);
            }
            HashMap<StringName, Transform3D> sampled;
            for (const ClipTrack &track: clip.tracks) {
                const Transform3D *own = p_instance.part_local_transforms.getptr(track.part);
                if (own == nullptr) {
                    continue;
                }
                Transform3D *pose = sampled.getptr(track.part);
                if (pose == nullptr) {
                    pose = &sampled.insert(track.part, *own)->value;
                }
                const Vector3 scale = pose->basis.get_scale();
                const Quaternion rotation = pose->basis.get_rotation_quaternion();
                switch (track.type) {
                    case Animation::TYPE_POSITION_3D:
                        pose->origin = clip.animation->position_track_interpolate(track.track, time);
                        break;
                    case Animation::TYPE_ROTATION_3D:
                        pose->basis = Basis(clip.animation->rotation_track_interpolate(track.track, time))
                                              .scaled_local(scale);
                        break;
                    case Animation::TYPE_SCALE_3D:
                        pose->basis = Basis(rotation).scaled_local(
                                clip.animation->scale_track_interpolate(track.track, time));
                        break;
                    default:
                        break;
                }
            }
            for (const KeyValue<StringName, Transform3D> &part: sampled) {
                p_instance.channel_poses[part.key] =
                        p_instance.part_local_transforms[part.key].affine_inverse() * part.value;
            }
        }
        return lit_changed;
    }

    /// A channel's value a sound or an emitter plays of: a light group's (LIGHT_CHANNEL_PREFIX) as the
    /// backend lights it, its one author, the rest as the instance's owner sets them; the default of
    /// none or of a channel not set
    double SceneModelRenderingBackend::_get_channel(
            const InstanceData &p_instance, const StringName &p_channel, double p_default) {
        if (p_channel.is_empty()) {
            return p_default;
        }
        const float *group_level = p_instance.group_levels.getptr(p_channel);
        if (group_level != nullptr) {
            return static_cast<double>(*group_level);
        }
        return static_cast<double>(_channel_value(p_instance, p_channel, p_default));
    }

    /// A part's pose on top of its own transform: its channel's, the one writer of a part its data
    /// drives - a pose set for it too (instance_set_part_poses()) is left out - else the one set
    Transform3D SceneModelRenderingBackend::_get_part_pose(const InstanceData &p_instance, const StringName &p_part) {
        const Transform3D *channel_pose = p_instance.channel_poses.getptr(p_part);
        if (channel_pose != nullptr) {
            return *channel_pose;
        }
        const Variant pose = p_instance.part_poses.get(p_part, Variant());
        return pose.get_type() == Variant::TRANSFORM3D ? Transform3D(pose) : Transform3D();
    }

    /// A mesh or a shape in the model's space by the nodes down to it, each posed on top of its own
    /// transform
    Transform3D SceneModelRenderingBackend::_get_path_transform(
            const InstanceData &p_instance, const Vector<StringName> &p_names,
            const Vector<Transform3D> &p_transforms) {
        Transform3D transform;
        for (int64_t index = 0; index < p_names.size(); ++index) {
            transform = transform * p_transforms[index] * _get_part_pose(p_instance, p_names[index]);
        }
        // the end of a part repeated after its last copy
        if (!p_instance.repeat.end.is_empty() && p_names.has(p_instance.repeat.end)) {
            transform = transform.translated(_repeat_end_shift(p_instance));
        }
        return transform;
    }

    /// The count of its middle part an instance draws: its own, else the model's; 1 of a model of none
    int64_t SceneModelRenderingBackend::_repeat_count(const InstanceData &p_instance) {
        if (p_instance.repeat.middle.is_empty() || p_instance.repeat.step.is_zero_approx()) {
            return 1;
        }
        return p_instance.repeat_count > 0 ? p_instance.repeat_count : p_instance.repeat.count;
    }

    /// Where the end of a part repeated stands from where the model has it, in the model's frame: after
    /// the copies past the middle's own
    Vector3 SceneModelRenderingBackend::_repeat_end_shift(const InstanceData &p_instance) {
        return p_instance.repeat.step * static_cast<real_t>(_repeat_count(p_instance) - 1);
    }

    /// Whether no node down to a mesh or a shape is hidden (_is_part_visible())
    bool
    SceneModelRenderingBackend::_is_path_visible(const InstanceData &p_instance, const Vector<StringName> &p_names) {
        for (const StringName &name: p_names) {
            if (!_is_part_visible(p_instance, name)) {
                return false;
            }
        }
        return true;
    }

    /// Whether a part is drawn: as instance_set_part_visible() tells, else as its channel shows it
    /// (visibility_control), else as the model has it - the format's visible of its KHR_node_visibility
    /// applies until a channel changes it - and a lens of a state of its light (light_state) only while
    /// its light is in that state
    bool SceneModelRenderingBackend::_is_part_visible(const InstanceData &p_instance, const StringName &p_part) {
        const bool *visible = p_instance.part_visible.getptr(p_part);
        if (visible != nullptr) {
            return *visible;
        }
        const bool *shown = p_instance.channel_visible.getptr(p_part);
        if (shown != nullptr ? !*shown : p_instance.part_model_hidden.has(p_part)) {
            return false;
        }
        const LightState *state = p_instance.lens_states.getptr(p_part);
        if (state == nullptr) {
            return true;
        }
        const float *level = p_instance.lens_levels.getptr(p_part);
        return (level != nullptr && *level > 0.0F) == (*state == LIGHT_STATE_ON);
    }

    bool SceneModelRenderingBackend::_is_lens(const InstanceData &p_instance, const MeshPart &p_mesh) {
        for (const LensControl &lens: p_instance.lens_controls) {
            if (p_mesh.path_names.has(lens.part)) {
                return true;
            }
        }
        return false;
    }

    /// What a surface of the mesh is drawn with instead of its own material: the override of the
    /// deepest part above it that has one, else its material - its own, or the one of the replaceable
    /// textures of its slot - lit, while a self-illumination is set on a part above it or on the
    /// instance, that much when it is an emissive one; null for its own. A mesh of more materials
    /// keeps the others: only its emissive surfaces are lit.
    Ref<Material> SceneModelRenderingBackend::_get_surface_material(
            const InstanceData &p_instance, const MeshPart &p_mesh, const int p_surface) const {
        float energy = p_instance.emission_energy;
        for (int64_t index = p_mesh.path_names.size() - 1; index >= 0; --index) {
            const Ref<Material> *material = p_instance.part_materials.getptr(p_mesh.path_names[index]);
            if (material != nullptr && material->is_valid()) {
                return *material;
            }
        }
        for (const StringName &name: p_mesh.path_names) {
            const float *part_energy = p_instance.part_emission.getptr(name);
            if (part_energy != nullptr && *part_energy >= 0.0F) {
                energy = *part_energy;
            }
        }
        // a lens of a light dimmed by a channel: its own emission at the light's level, the one
        // writer of it (a self-illumination set for it too is left out)
        float lens_level = -1.0F;
        for (const StringName &name: p_mesh.path_names) {
            const float *level = p_instance.lens_levels.getptr(name);
            if (level != nullptr) {
                lens_level = *level;
            }
        }
        // the model's own material, or its painting's, under a slot's replaceable textures
        const Ref<Material> model_material = p_mesh.mesh->surface_get_material(p_surface);
        const Ref<Material> painted = _get_painting_material(p_instance, p_mesh, p_surface);
        const Ref<Material> source = painted.is_valid() ? painted : model_material;
        const Ref<Material> *replaced =
                model_material.is_valid() ? p_instance.material_overrides.getptr(model_material->get_rid()) : nullptr;
        if (replaced == nullptr && source.is_valid()) {
            replaced = p_instance.replaced_materials.getptr(source->get_rid());
        }
        Ref<Material> material = replaced != nullptr ? *replaced : painted;
        if (energy < 0.0F && lens_level < 0.0F) {
            return material;
        }
        const Ref<BaseMaterial3D> own = material.is_valid() ? material : source;
        if (own.is_null() || !own->get_feature(BaseMaterial3D::FEATURE_EMISSION)) {
            return material;
        }
        Ref<BaseMaterial3D> lit = own->duplicate();
        lit->set_emission_energy_multiplier(
                lens_level >= 0.0F ? own->get_emission_energy_multiplier() * lens_level : energy);
        return lit;
    }

    Node3D *SceneModelRenderingBackend::_sound_holder() {
        Node3D *holder = Object::cast_to<Node3D>(ObjectDB::get_instance(sound_holder));
        if (holder != nullptr) {
            return holder;
        }
        SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
        if (tree == nullptr || tree->get_root() == nullptr) {
            return nullptr;
        }
        holder = memnew(Node3D);
        holder->set_name("ModelSounds");
        tree->get_root()->add_child(holder);
        sound_holder = ObjectID(holder->get_instance_id());
        return holder;
    }

    Node3D *SceneModelRenderingBackend::_get_root(const InstanceData &p_instance) const {
        return Object::cast_to<Node3D>(ObjectDB::get_instance(p_instance.root_id));
    }

    /// Where the instance's meshes, nodes and collision shapes stand, of their parts' poses
    /* The emitters where their nodes are, drawn while the instance and their nodes are, at their
     * channels' levels - of their level of none without a value */
    void SceneModelRenderingBackend::_apply_emitters(const InstanceData &p_instance) const {
        SmokeServer *smoke = SmokeServer::get_instance();
        if (smoke == nullptr) {
            return;
        }
        for (int index = 0; index < p_instance.emitters.size(); ++index) {
            const EmitterControl &control = p_instance.emitter_controls[index];
            const RID &emitter = p_instance.emitters[index];
            smoke->smoke_set_transform(
                    emitter, p_instance.transform *
                                     _get_path_transform(p_instance, control.path_names, control.path_transforms));
            smoke->smoke_set_visible(emitter, p_instance.visible && _is_path_visible(p_instance, control.path_names));
            const double level = _get_channel(p_instance, control.channel, control.default_value);
            smoke->smoke_set_intensity(emitter, static_cast<float>(CLAMP(level, 0.0, 1.0)));
        }
    }

    /* The sounds played of their channels as their sound_control.play says (PLAY_ALWAYS...): one of a
     * state of its channel (always, never, nonzero, zero) is on in it - a looped one played while it
     * is, a one-shot started as it comes to be - as loud as the value of "nonzero", fully of the rest;
     * "rising" and "falling" started as the value rises of 0, as loud as it is then, and as it falls to
     * 0, as loud as it was. A hidden instance's are silent. The value a channel plays of is its owner's
     * to tell: gnd-sfx's players only play (GltfAudioEmitters), of every instancer */
    void SceneModelRenderingBackend::_apply_sounds(InstanceData &p_instance) const {
        for (const SoundControl &control: p_instance.sound_controls) {
            if (control.play.is_empty()) {
                continue;
            }
            const double level = _get_channel(p_instance, control.channel, control.default_value);
            const SoundState *was = p_instance.sound_states.getptr(control.part);
            const bool zero = Math::is_zero_approx(level);
            const bool on =
                    p_instance.visible && (control.play == PLAY_ALWAYS || (control.play == PLAY_NONZERO && !zero) ||
                                           (control.play == PLAY_ZERO && zero));
            const bool rose = was != nullptr && Math::is_zero_approx(was->level) && !zero;
            const bool fell = was != nullptr && !Math::is_zero_approx(was->level) && zero;
            const bool edge = control.play == PLAY_RISING ? rose : control.play == PLAY_FALLING && fell;
            double gain = control.play == PLAY_NONZERO || control.play == PLAY_RISING ? level : 1.0;
            if (control.play == PLAY_FALLING && was != nullptr) {
                gain = was->level;
            }
            const bool came_on = on && (was == nullptr || !was->on);
            for (const SoundPlayer &sound: control.players) {
                Node3D *player = Object::cast_to<Node3D>(ObjectDB::get_instance(sound.player));
                if (player == nullptr) {
                    continue;
                }
                const bool playing = player->call("is_playing", GltfAudioEmitters::SOUND_EVENT);
                // started anew: a one-shot as its state comes on, or at its channel's rise or fall
                const bool start = p_instance.visible && (edge || (!sound.looped && came_on));
                const bool stop = !p_instance.visible || control.play == PLAY_NEVER || (sound.looped && !on && !edge);
                if (start || on) {
                    player->call("set_parameter", GltfAudioEmitters::LEVEL_PARAMETER, gain);
                }
                if (playing && (start || stop)) {
                    player->call("stop", GltfAudioEmitters::SOUND_EVENT);
                }
                if (start || (sound.looped && on && !playing)) {
                    player->call("play", GltfAudioEmitters::SOUND_EVENT);
                }
            }
            p_instance.sound_states[control.part] = SoundState{level, on};
        }
    }


    void SceneModelRenderingBackend::_apply_poses(InstanceData &p_instance) const {
        if (!p_instance.built) {
            return;
        }
        _apply_emitters(p_instance);
        _apply_sounds(p_instance);
        PhysicsServer3D *ps = PhysicsServer3D::get_singleton();
        for (int index = 0; index < p_instance.bodies.size(); ++index) {
            const ShapePart &shape = p_instance.shapes[index];
            ps->body_set_state(
                    p_instance.bodies[index], PhysicsServer3D::BODY_STATE_TRANSFORM,
                    p_instance.transform * _get_path_transform(p_instance, shape.path_names, shape.path_transforms));
        }
        if (p_instance.instancer == ModelRenderingServer::INSTANCER_OPTIMIZED) {
            RenderingServer *rs = RenderingServer::get_singleton();
            for (int index = 0; index < p_instance.meshes.size(); ++index) {
                const MeshPart &mesh = p_instance.meshes[index];
                rs->instance_set_transform(
                        p_instance.render_instances[index],
                        p_instance.transform * _get_path_transform(p_instance, mesh.path_names, mesh.path_transforms));
            }
            for (int index = 0; index < p_instance.glare_instances.size(); ++index) {
                const LightControl &control = p_instance.light_controls[index];
                if (!p_instance.glare_instances[index].is_valid()) {
                    continue;
                }
                rs->instance_set_transform(
                        p_instance.glare_instances[index],
                        p_instance.transform *
                                _get_path_transform(p_instance, control.path_names, control.path_transforms));
            }
            for (int index = 0; index < p_instance.light_instances.size(); ++index) {
                const LightControl &control = p_instance.light_controls[index];
                if (!p_instance.light_instances[index].is_valid()) {
                    continue;
                }
                rs->instance_set_transform(
                        p_instance.light_instances[index],
                        p_instance.transform *
                                _get_path_transform(p_instance, control.path_names, control.path_transforms));
            }
            for (int index = 0; index < p_instance.probe_instances.size(); ++index) {
                const ProbeControl &control = p_instance.probe_controls[index];
                rs->instance_set_transform(
                        p_instance.probe_instances[index],
                        p_instance.transform *
                                _get_path_transform(p_instance, control.path_names, control.path_transforms));
            }
            // its sounds' players under the holder, where their nodes stand
            for (const SoundControl &control: p_instance.sound_controls) {
                const Transform3D placed = p_instance.transform *
                                           _get_path_transform(p_instance, control.path_names, control.path_transforms);
                for (const SoundPlayer &sound: control.players) {
                    Node3D *player = Object::cast_to<Node3D>(ObjectDB::get_instance(sound.player));
                    if (player != nullptr) {
                        player->set_transform(placed);
                    }
                }
            }
            return;
        }
        Node3D *root = _get_root(p_instance);
        if (root == nullptr) {
            return;
        }
        for (const KeyValue<StringName, Transform3D> &part: p_instance.part_local_transforms) {
            Node3D *node = Object::cast_to<Node3D>(root->get_node_or_null(NodePath(String(part.key))));
            if (node == nullptr) {
                continue;
            }
            Transform3D transform = part.value * _get_part_pose(p_instance, part.key);
            // the end of a part repeated after its last copy, its shift in its parent's frame
            if (part.key == p_instance.repeat.end) {
                const Transform3D parent = p_instance.part_model_transforms[part.key] * part.value.affine_inverse();
                transform = transform.translated(parent.basis.inverse().xform(_repeat_end_shift(p_instance)));
            }
            node->set_transform(transform);
        }
    }

    /// What is set on the instance onto what it draws
    void SceneModelRenderingBackend::_apply(InstanceData &p_instance) const {
        if (!p_instance.built) {
            return;
        }
        _apply_poses(p_instance);
        RenderingServer *rs = RenderingServer::get_singleton();
        // the copies of the middle part repeated, where the instance stands - as the model's root stands
        // built as nodes - drawn as the middle part's meshes are
        {
            const Node3D *root = _get_root(p_instance);
            const Transform3D frame =
                    root != nullptr && root->is_inside_tree() ? root->get_global_transform() : p_instance.transform;
            for (int index = 0; index < p_instance.repeat_instances.size(); ++index) {
                const RID copies = p_instance.repeat_instances[index];
                const MeshPart &mesh = p_instance.meshes[p_instance.repeat_meshes[index]];
                rs->instance_set_scenario(copies, p_instance.scenario);
                rs->instance_set_transform(copies, frame);
                rs->instance_set_visible(copies, p_instance.visible && _is_path_visible(p_instance, mesh.path_names));
                rs->instance_set_layer_mask(copies, p_instance.layer_mask);
                // a multimesh is drawn of its mesh's own materials: a mesh of the materials the middle
                // part is drawn with now (a skin's, a part's own), the model's of none of its own - made
                // only as they change
                const Ref<Mesh> &kept = p_instance.repeat_drawn_meshes[index];
                bool kept_drawn = true;
                bool own_drawn = true;
                Vector<Ref<Material>> materials;
                for (int surface = 0; surface < mesh.mesh->get_surface_count(); ++surface) {
                    Ref<Material> material = _get_surface_material(p_instance, mesh, surface);
                    if (material.is_null()) {
                        material = mesh.mesh->surface_get_material(surface);
                    }
                    kept_drawn = kept_drawn && material == kept->surface_get_material(surface);
                    own_drawn = own_drawn && material == mesh.mesh->surface_get_material(surface);
                    materials.push_back(material);
                }
                if (kept_drawn) {
                    continue;
                }
                Ref<Mesh> drawn = mesh.mesh;
                if (!own_drawn) {
                    drawn = mesh.mesh->duplicate();
                    for (int surface = 0; surface < materials.size(); ++surface) {
                        drawn->surface_set_material(surface, materials[surface]);
                    }
                }
                p_instance.repeat_drawn_meshes.set(index, drawn);
                rs->multimesh_set_mesh(p_instance.repeat_multimeshes[index], drawn->get_rid());
            }
        }
        // the collision shapes where the meshes of their parts are (_apply_poses()); none of a part hidden
        PhysicsServer3D *ps = PhysicsServer3D::get_singleton();
        for (int index = 0; index < p_instance.bodies.size(); ++index) {
            ps->body_set_shape_disabled(
                    p_instance.bodies[index], 0,
                    !p_instance.visible || !_is_path_visible(p_instance, p_instance.shapes[index].path_names));
        }
        // a static instance's lights (a scenery's lamp) of the scenery's brightness and fog
        const bool scenery = p_instance.instance_kind == ModelRenderingServer::INSTANCE_KIND_STATIC;
        const ProjectSettings *settings = ProjectSettings::get_singleton();
        const float scenery_energy = _light_energy_scale(p_instance);
        const float scenery_fog_energy = static_cast<float>(settings->get_setting(
                SCENERY_LIGHT_VOLUMETRIC_FOG_ENERGY_SETTING, DEFAULT_SCENERY_LIGHT_VOLUMETRIC_FOG_ENERGY));
        if (p_instance.instancer == ModelRenderingServer::INSTANCER_OPTIMIZED) {
            p_instance.drawn_materials.clear();
            for (int index = 0; index < p_instance.meshes.size(); ++index) {
                const MeshPart &mesh = p_instance.meshes[index];
                const RID render_instance = p_instance.render_instances[index];
                rs->instance_set_scenario(render_instance, p_instance.scenario);
                rs->instance_set_visible(
                        render_instance, p_instance.visible && _is_path_visible(p_instance, mesh.path_names));
                rs->instance_set_layer_mask(render_instance, p_instance.layer_mask);
                for (int surface = 0; surface < mesh.mesh->get_surface_count(); ++surface) {
                    const Ref<Material> material = _get_surface_material(p_instance, mesh, surface);
                    if (material.is_valid()) {
                        p_instance.drawn_materials.push_back(material);
                    }
                    rs->instance_set_surface_override_material(
                            render_instance, surface, material.is_valid() ? material->get_rid() : RID());
                }
                const Ref<Material> overlay = _get_mesh_overlay(p_instance, mesh);
                rs->instance_geometry_set_material_overlay(
                        render_instance, overlay.is_valid() ? overlay->get_rid() : RID());
                for (const Variant &name: p_instance.shader_parameters.keys()) {
                    rs->instance_geometry_set_shader_parameter(
                            render_instance, name, p_instance.shader_parameters[name]);
                }
            }
            // the glares of the lamps lit, at their levels
            for (int index = 0; index < p_instance.glare_instances.size(); ++index) {
                const LightControl &control = p_instance.light_controls[index];
                const float *level = p_instance.light_levels.getptr(control.part);
                const float lit = level != nullptr ? *level : 0.0F;
                const RID glare = p_instance.glare_instances[index];
                if (!glare.is_valid()) {
                    continue;
                }
                rs->instance_set_scenario(glare, p_instance.scenario);
                rs->instance_set_layer_mask(glare, p_instance.layer_mask);
                rs->instance_set_visible(
                        glare, p_instance.visible && lit > 0.0F && _is_path_visible(p_instance, control.path_names));
                rs->instance_geometry_set_shader_parameter(glare, GLARE_LEVEL_PARAMETER, lit);
            }
            // the lights at their levels, as built as nodes (below)
            for (int index = 0; index < p_instance.light_instances.size(); ++index) {
                const LightControl &control = p_instance.light_controls[index];
                const float *level = p_instance.light_levels.getptr(control.part);
                const RID light_instance = p_instance.light_instances[index];
                if (!light_instance.is_valid() || level == nullptr) {
                    continue;
                }
                const RID light = p_instance.lights[index];
                rs->light_set_param(
                        light, RenderingServer::LIGHT_PARAM_ENERGY, control.energy * *level * scenery_energy);
                if (scenery) {
                    rs->light_set_param(light, RenderingServer::LIGHT_PARAM_VOLUMETRIC_FOG_ENERGY, scenery_fog_energy);
                }
                rs->instance_set_scenario(light_instance, p_instance.scenario);
                rs->instance_set_visible(
                        light_instance,
                        p_instance.visible && *level > 0.0F && _is_path_visible(p_instance, control.path_names));
            }
            // the reflection probes, shown with their parts
            for (int index = 0; index < p_instance.probe_instances.size(); ++index) {
                const RID probe = p_instance.probe_instances[index];
                rs->instance_set_scenario(probe, p_instance.scenario);
                rs->instance_set_layer_mask(probe, p_instance.layer_mask);
                rs->instance_set_visible(
                        probe, p_instance.visible &&
                                       _is_path_visible(p_instance, p_instance.probe_controls[index].path_names));
            }
            return;
        }
        Node3D *root = _get_root(p_instance);
        if (root == nullptr) {
            return;
        }
        root->set_transform(p_instance.node_transform);
        root->set_visible(p_instance.visible);
        // the parts it governs the visibility of - hidden by the model, set shown or hidden, a lens of
        // a state of its light - the others as whoever else shows them leaves them (a cab's controls)
        for (const KeyValue<StringName, Transform3D> &part: p_instance.part_local_transforms) {
            if (!p_instance.part_visible.has(part.key) && !p_instance.part_model_hidden.has(part.key) &&
                !p_instance.lens_states.has(part.key)) {
                continue;
            }
            Node3D *node = Object::cast_to<Node3D>(root->get_node_or_null(NodePath(String(part.key))));
            if (node == nullptr) {
                continue;
            }
            node->set_visible(_is_part_visible(p_instance, part.key));
        }
        // the lights the channels dim, at their levels - off at 0, a static instance's (a scenery's
        // lamp) of the scenery's brightness and fog
        for (const LightControl &control: p_instance.light_controls) {
            Light3D *light = Object::cast_to<Light3D>(root->get_node_or_null(NodePath(String(control.part))));
            const float *level = p_instance.light_levels.getptr(control.part);
            if (light == nullptr || level == nullptr) {
                continue;
            }
            light->set_param(Light3D::PARAM_ENERGY, control.energy * *level * scenery_energy);
            if (scenery) {
                light->set_param(Light3D::PARAM_VOLUMETRIC_FOG_ENERGY, scenery_fog_energy);
            }
            // hidden with a node above it as well (KHR_node_visibility's hidden subtree)
            light->set_visible(_is_path_visible(p_instance, control.path_names) && *level > 0.0F);
        }
        // the glares of the lamps lit, at their levels
        for (int index = 0; index < p_instance.glare_nodes.size(); ++index) {
            MeshInstance3D *glare =
                    Object::cast_to<MeshInstance3D>(ObjectDB::get_instance(p_instance.glare_nodes[index]));
            if (glare == nullptr) {
                continue;
            }
            const float *lit = p_instance.light_levels.getptr(p_instance.light_controls[index].part);
            const float level = lit != nullptr ? *lit : 0.0F;
            glare->set_visible(level > 0.0F);
            // its lamp's colour and beam given as it stands in the tree, where its instance keeps them
            glare->set_instance_shader_parameter(GLARE_COLOR_PARAMETER, p_instance.light_controls[index].color);
            glare->set_instance_shader_parameter(GLARE_COS_OUTER_PARAMETER, p_instance.light_controls[index].cos_outer);
            glare->set_instance_shader_parameter(GLARE_LEVEL_PARAMETER, level);
            glare->set_layer_mask(p_instance.layer_mask);
        }
        for (const MeshPart &mesh: p_instance.meshes) {
            MeshInstance3D *mesh_instance = Object::cast_to<MeshInstance3D>(
                    root->get_node_or_null(NodePath(String(mesh.path_names[mesh.path_names.size() - 1]))));
            if (mesh_instance == nullptr) {
                continue;
            }
            for (int surface = 0; surface < mesh.mesh->get_surface_count(); ++surface) {
                mesh_instance->set_surface_override_material(surface, _get_surface_material(p_instance, mesh, surface));
            }
            mesh_instance->set_material_overlay(_get_mesh_overlay(p_instance, mesh));
            mesh_instance->set_layer_mask(p_instance.layer_mask);
            for (const Variant &name: p_instance.shader_parameters.keys()) {
                mesh_instance->set_instance_shader_parameter(name, p_instance.shader_parameters[name]);
            }
        }
    }

    /// What the instance draws freed; what is set on it stays
    void SceneModelRenderingBackend::_clear(InstanceData &p_instance) {
        RenderingServer *rs = RenderingServer::get_singleton();
        // its sounds' players: under its nodes they go with its root below, under the holder freed here
        const Node3D *holder = Object::cast_to<Node3D>(ObjectDB::get_instance(sound_holder));
        for (SoundControl &control: p_instance.sound_controls) {
            for (const SoundPlayer &sound: control.players) {
                Node *player = Object::cast_to<Node>(ObjectDB::get_instance(sound.player));
                if (player != nullptr && holder != nullptr && player->get_parent() == holder) {
                    player->queue_free();
                }
            }
            control.players.clear();
        }
        for (const RID &render_instance: p_instance.render_instances) {
            rs->free_rid(render_instance);
        }
        p_instance.render_instances.clear();
        for (const RID &copies: p_instance.repeat_instances) {
            rs->free_rid(copies);
        }
        p_instance.repeat_instances.clear();
        for (const RID &multimesh: p_instance.repeat_multimeshes) {
            rs->free_rid(multimesh);
        }
        p_instance.repeat_multimeshes.clear();
        p_instance.repeat_meshes.clear();
        p_instance.repeat_drawn_meshes.clear();
        for (const RID &glare: p_instance.glare_instances) {
            if (glare.is_valid()) {
                rs->free_rid(glare);
            }
        }
        p_instance.glare_instances.clear();
        for (const RID &light_instance: p_instance.light_instances) {
            if (light_instance.is_valid()) {
                rs->free_rid(light_instance);
            }
        }
        p_instance.light_instances.clear();
        for (const RID &light: p_instance.lights) {
            if (light.is_valid()) {
                rs->free_rid(light);
            }
        }
        p_instance.lights.clear();
        for (const RID &probe: p_instance.probe_instances) {
            rs->free_rid(probe);
        }
        p_instance.probe_instances.clear();
        for (const RID &probe: p_instance.probes) {
            rs->free_rid(probe);
        }
        p_instance.probes.clear();
        // a glare and a probe built as nodes go with the scene's root, freed here too
        p_instance.probe_nodes.clear();
        p_instance.glare_nodes.clear();
        p_instance.drawn_materials.clear();
        PhysicsServer3D *ps = PhysicsServer3D::get_singleton();
        for (const RID &body: p_instance.bodies) {
            ps->free_rid(body);
        }
        p_instance.bodies.clear();
        if (SmokeServer *smoke = SmokeServer::get_instance(); smoke != nullptr) {
            for (const RID &emitter: p_instance.emitters) {
                smoke->smoke_free(emitter);
            }
        }
        p_instance.emitters.clear();
        Node3D *root = _get_root(p_instance);
        if (root != nullptr) {
            root->queue_free();
        }
        p_instance.root_id = ObjectID();
        p_instance.built = false;
    }

    RID SceneModelRenderingBackend::instance_create(
            const Ref<Resource> &p_model, const Instancer p_instancer, const InstanceKind p_instance_kind) {
        const Ref<PackedScene> model = p_model;
        ERR_FAIL_COND_V(model.is_null(), RID());
        const RID rid = UtilityFunctions::rid_from_int64(UtilityFunctions::rid_allocate_id());
        InstanceData &instance = instances[rid];
        instance.model = model;
        instance.instancer = p_instancer;
        instance.instance_kind = p_instance_kind;
        _read_model(instance);
        _model_follow(instance);
        emit_signal(instance_created_signal, rid);
        return rid;
    }

    /// The changes of an instance's model followed from now on - its changed signal, connected once a
    /// model - the instance marked read of the model as it is now
    void SceneModelRenderingBackend::_model_follow(InstanceData &p_instance) {
        if (p_instance.model.is_null()) {
            return;
        }
        const uint64_t model = p_instance.model->get_instance_id();
        if (!model_versions.has(model)) {
            model_versions[model] = 0;
            p_instance.model->connect(
                    "changed", callable_mp(this, &SceneModelRenderingBackend::_on_model_changed).bind(model));
        }
        p_instance.model_version = model_versions[model];
    }

    void SceneModelRenderingBackend::_on_model_changed(const uint64_t p_model) {
        model_versions[p_model] += 1;
    }

    /// Nothing is loaded until the camera comes within p_range_end of it (SceneryStreamingServer);
    /// a scene has no skins and is drawn whole, so p_skins and p_range_begin say nothing to it
    RID SceneModelRenderingBackend::instance_register(
            const String &p_name, const PackedStringArray & /* p_skins */, const Transform3D &p_transform,
            const float /* p_range_begin */, const float p_range_end, const RID &p_scenario) {
        SceneryStreamingServer *streaming = SceneryStreamingServer::get_instance();
        ERR_FAIL_NULL_V(streaming, RID());
        const RID rid = UtilityFunctions::rid_from_int64(UtilityFunctions::rid_allocate_id());
        InstanceData &instance = instances[rid];
        instance.model_path = p_name;
        instance.transform = p_transform;
        instance.scenario = p_scenario;
        instance.stream_rid = streaming->stream_register(stream_owner, rid, p_transform.origin, p_range_end);
        emit_signal(instance_created_signal, rid);
        return rid;
    }

    void SceneModelRenderingBackend::_stream_build(const RID &p_instance, const Variant & /* p_preloaded */) {
        InstanceData *instance = instances.getptr(p_instance);
        if (instance == nullptr) {
            return;
        }
        if (instance->model.is_null()) {
            instance->model = model_load(instance->model_path);
            _read_model(*instance);
            _model_follow(*instance);
        }
        instance_build(p_instance);
    }

    /// Out of the camera's range the placement draws nothing and lets its scene go
    void SceneModelRenderingBackend::_stream_clear(const RID &p_instance) {
        InstanceData *instance = instances.getptr(p_instance);
        if (instance == nullptr) {
            return;
        }
        const bool built = instance->built;
        _clear(*instance);
        instance->model.unref();
        instance->meshes.clear();
        if (built) {
            emit_signal(instance_cleared_signal, p_instance);
        }
    }

    void SceneModelRenderingBackend::instance_free(const RID &p_instance) {
        InstanceData *found = instances.getptr(p_instance);
        ERR_FAIL_NULL(found);
        // taken out first: freeing the stream or the signal head may re-enter the backend
        InstanceData data = *found;
        instances.erase(p_instance);
        _clear(data);
        if (data.stream_rid.is_valid()) {
            SceneryStreamingServer *streaming = SceneryStreamingServer::get_instance();
            if (streaming != nullptr) {
                streaming->stream_free(data.stream_rid);
            }
        }
        if (data.signal_head.is_valid()) {
            SignallingServer *signalling = SignallingServer::get_instance();
            if (signalling != nullptr) {
                signalling->signal_head_free(data.signal_head);
            }
        }
        emit_signal(instance_freed_signal, p_instance);
    }

    /// Optimized: a RenderingServer instance a mesh, drawn within its node's distances from the camera,
    /// in its node's box; as nodes: a scene made of the model under the attached node, but its
    /// collision objects. Either: a kinematic PhysicsServer3D body a collision shape, in the space set.
    /// A dynamic instance moves: baked into SDFGI's distance field where a cascade found it, it would
    /// shade itself black after it has moved on - it takes the GI without making it
    /// (GeometryInstance3D::GI_MODE_DYNAMIC). So do a static instance's light layers (its lenses): shown,
    /// hidden and dimmed by their lights as the simulation runs, baked as a cascade found them they
    /// would light the model round them long after they went out
    void SceneModelRenderingBackend::instance_build(const RID &p_instance) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        _clear(*instance);
        if (instance->model.is_null()) {
            return;
        }
        // its model changed since it was read - its scene packed anew - read again as it is now
        const uint64_t *version = model_versions.getptr(instance->model->get_instance_id());
        if (version != nullptr && *version != instance->model_version) {
            _read_model(*instance);
            instance->model_version = *version;
        }
        const bool dynamic = instance->instance_kind == ModelRenderingServer::INSTANCE_KIND_DYNAMIC;
        if (instance->instancer == ModelRenderingServer::INSTANCER_OPTIMIZED) {
            RenderingServer *rs = RenderingServer::get_singleton();
            for (const MeshPart &mesh: instance->meshes) {
                const RID render_instance = rs->instance_create();
                rs->instance_set_base(render_instance, mesh.mesh->get_rid());
                if (dynamic || _is_lens(*instance, mesh)) {
                    rs->instance_geometry_set_flag(
                            render_instance, RenderingServer::INSTANCE_FLAG_USE_BAKED_LIGHT, false);
                    rs->instance_geometry_set_flag(
                            render_instance, RenderingServer::INSTANCE_FLAG_USE_DYNAMIC_GI, true);
                }
                // drawn within its node's distances, as the nodes are: a level of detail of the model
                rs->instance_geometry_set_visibility_range(
                        render_instance, mesh.visibility_range_begin, mesh.visibility_range_end,
                        mesh.visibility_range_begin_margin, mesh.visibility_range_end_margin,
                        mesh.visibility_range_fade_mode);
                if (mesh.custom_aabb.has_surface()) {
                    rs->instance_set_custom_aabb(render_instance, mesh.custom_aabb);
                }
                instance->render_instances.push_back(render_instance);
            }
            // each mesh drawn while the one it depends on is hidden for being near, as its node is
            for (int index = 0; index < instance->meshes.size(); ++index) {
                const StringName &parent = instance->meshes[index].visibility_parent;
                for (int other = 0; !parent.is_empty() && other < instance->meshes.size(); ++other) {
                    const Vector<StringName> &names = instance->meshes[other].path_names;
                    if (names[names.size() - 1] == parent) {
                        rs->instance_set_visibility_parent(
                                instance->render_instances[index], instance->render_instances[other]);
                        break;
                    }
                }
            }
        } else {
            Node3D *attached = Object::cast_to<Node3D>(ObjectDB::get_instance(instance->attached_id));
            ERR_FAIL_NULL_MSG(attached, "A scene model built as nodes is built under its attached Node3D");
            Node3D *root = Object::cast_to<Node3D>(instance->model->instantiate());
            ERR_FAIL_NULL_MSG(root, "A scene model's root is a Node3D");
            Vector<Node *> unbaked = {root};
            if (!dynamic) {
                unbaked.clear();
                for (const LensControl &lens: instance->lens_controls) {
                    if (Node *node = root->get_node_or_null(NodePath(String(lens.part))); node != nullptr) {
                        unbaked.push_back(node);
                    }
                }
            }
            for (Node *node: unbaked) {
                TypedArray<Node> geometries = node->find_children("*", "GeometryInstance3D", true, false);
                geometries.push_back(node);
                for (int i = 0; i < geometries.size(); i++) {
                    if (auto *geometry = Object::cast_to<GeometryInstance3D>(geometries[i]); geometry != nullptr) {
                        geometry->set_gi_mode(GeometryInstance3D::GI_MODE_DYNAMIC);
                    }
                }
            }
            // its collision shapes are the instance's bodies below, not the scene's own
            const TypedArray<Node> collision_objects = root->find_children("*", "CollisionObject3D", true, false);
            for (int64_t index = 0; index < collision_objects.size(); ++index) {
                Node *collision_object = Object::cast_to<Node>(collision_objects[index]);
                collision_object->get_parent()->remove_child(collision_object);
                memdelete(collision_object);
            }
            attached->add_child(root);
            instance->root_id = root->get_instance_id();
        }
        // the copies of its middle part repeated after its own, each mesh's a multimesh drawn of the mesh
        // as the model places it, a step further each
        if (const int64_t count = _repeat_count(*instance); count > 1) {
            RenderingServer *rs = RenderingServer::get_singleton();
            for (int index = 0; index < instance->meshes.size(); ++index) {
                const MeshPart &mesh = instance->meshes[index];
                if (!mesh.path_names.has(instance->repeat.middle)) {
                    continue;
                }
                const RID multimesh = rs->multimesh_create();
                // each copy's number in its custom data (INSTANCE_CUSTOM.r), the part's own 0
                rs->multimesh_allocate_data(
                        multimesh, static_cast<int>(count - 1), RenderingServer::MULTIMESH_TRANSFORM_3D, false, true);
                rs->multimesh_set_mesh(multimesh, mesh.mesh->get_rid());
                const Transform3D placed = _get_path_transform(*instance, mesh.path_names, mesh.path_transforms);
                for (int64_t copy = 1; copy < count; ++copy) {
                    rs->multimesh_instance_set_transform(
                            multimesh, static_cast<int>(copy - 1),
                            placed.translated(instance->repeat.step * static_cast<real_t>(copy)));
                    rs->multimesh_instance_set_custom_data(
                            multimesh, static_cast<int>(copy - 1), Color(static_cast<float>(copy), 0.0F, 0.0F, 0.0F));
                }
                const RID copies = rs->instance_create();
                rs->instance_set_base(copies, multimesh);
                instance->repeat_multimeshes.push_back(multimesh);
                instance->repeat_instances.push_back(copies);
                instance->repeat_meshes.push_back(index);
                instance->repeat_drawn_meshes.push_back(mesh.mesh);
            }
        }
        // its sounds' players of gnd-sfx, made of their nodes' sounds (GltfAudioEmitters) - a scene keeps none:
        // under their nodes, else - an instance of no nodes - under the backend's holder, where their nodes
        // stand (_apply_poses()); each cut beyond gnd-sfx's hard cut distance by gnd-sfx itself
        {
            Node3D *root = _get_root(*instance);
            for (SoundControl &control: instance->sound_controls) {
                Node *node = root != nullptr ? root->get_node_or_null(NodePath(String(control.part))) : nullptr;
                Node *parent = node;
                if (parent == nullptr && root == nullptr) {
                    parent = _sound_holder();
                }
                for (const Variant &item: parent != nullptr ? control.sounds : Array()) {
                    const Dictionary sound = item;
                    Node3D *player = GltfAudioEmitters::player_make(
                            sound.get(GltfAudioEmitters::SOUND_STREAM, Variant()),
                            sound.get(GltfAudioEmitters::SOUND_SOURCE, Dictionary()),
                            sound.get(GltfAudioEmitters::SOUND_EMITTER, Dictionary()));
                    if (player == nullptr) {
                        continue;
                    }
                    player->set_name(GltfAudioEmitters::SOUND_NODE_NAME);
                    parent->add_child(player, true, Node::INTERNAL_MODE_BACK);
                    control.players.push_back(
                            SoundPlayer{
                                    ObjectID(player->get_instance_id()),
                                    Dictionary(sound.get(GltfAudioEmitters::SOUND_SOURCE, Dictionary()))
                                            .get(GltfAudioEmitters::SOURCE_LOOP_KEY, false),
                            });
                }
            }
        }
        // a glare a lamp, drawn while it is lit (_apply()); none without its material
        if (glare_material.is_valid()) {
            RenderingServer *rs = RenderingServer::get_singleton();
            Node3D *root = _get_root(*instance);
            for (const LightControl &control: instance->light_controls) {
                // a light of no glare keeps its place of none: the glares by the lights' own order
                if (!control.glare) {
                    if (instance->instancer == ModelRenderingServer::INSTANCER_OPTIMIZED) {
                        instance->glare_instances.push_back(RID());
                    } else {
                        instance->glare_nodes.push_back(ObjectID());
                    }
                    continue;
                }
                if (instance->instancer == ModelRenderingServer::INSTANCER_OPTIMIZED) {
                    const RID glare = rs->instance_create();
                    rs->instance_set_base(glare, glare_mesh->get_rid());
                    rs->instance_geometry_set_material_override(glare, glare_material->get_rid());
                    rs->instance_geometry_set_cast_shadows_setting(glare, RenderingServer::SHADOW_CASTING_SETTING_OFF);
                    rs->instance_geometry_set_shader_parameter(glare, GLARE_COLOR_PARAMETER, control.color);
                    rs->instance_geometry_set_shader_parameter(glare, GLARE_COS_OUTER_PARAMETER, control.cos_outer);
                    instance->glare_instances.push_back(glare);
                    continue;
                }
                Node3D *light =
                        root != nullptr
                                ? Object::cast_to<Node3D>(root->get_node_or_null(NodePath(String(control.part))))
                                : nullptr;
                if (light == nullptr) {
                    // a place kept: the glares by the lights' own order
                    instance->glare_nodes.push_back(ObjectID());
                    continue;
                }
                MeshInstance3D *glare = memnew(MeshInstance3D);
                glare->set_mesh(glare_mesh);
                glare->set_material_override(glare_material);
                glare->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
                light->add_child(glare, false, Node::INTERNAL_MODE_BACK);
                instance->glare_nodes.push_back(ObjectID(glare->get_instance_id()));
            }
        }
        // its lights drawn optimized, as their nodes are: a light and an instance of it each, lit as
        // their levels say (_apply()); a directional one keeps its place of none
        if (instance->instancer == ModelRenderingServer::INSTANCER_OPTIMIZED) {
            RenderingServer *rs = RenderingServer::get_singleton();
            for (const LightControl &control: instance->light_controls) {
                RID light;
                if (control.type == RenderingServer::LIGHT_SPOT) {
                    light = rs->spot_light_create();
                } else if (control.type == RenderingServer::LIGHT_AREA) {
                    light = rs->area_light_create();
                    rs->light_area_set_size(light, control.area_size);
                    rs->light_area_set_normalize_energy(light, control.area_normalize_energy);
                } else if (control.type == RenderingServer::LIGHT_OMNI) {
                    light = rs->omni_light_create();
                }
                if (!light.is_valid()) {
                    instance->lights.push_back(RID());
                    instance->light_instances.push_back(RID());
                    continue;
                }
                rs->light_set_color(light, control.color);
                for (int param = 0; param < control.params.size(); ++param) {
                    rs->light_set_param(light, static_cast<RenderingServer::LightParam>(param), control.params[param]);
                }
                rs->light_set_shadow(light, control.shadow);
                const RID light_instance = rs->instance_create();
                rs->instance_set_base(light_instance, light);
                instance->lights.push_back(light);
                instance->light_instances.push_back(light_instance);
            }
        }
        // its reflection probes, of the boxes the model gives them
        for (const ProbeControl &control: instance->probe_controls) {
            if (instance->instancer == ModelRenderingServer::INSTANCER_OPTIMIZED) {
                RenderingServer *rs = RenderingServer::get_singleton();
                const RID probe = rs->reflection_probe_create();
                rs->reflection_probe_set_size(probe, control.size);
                rs->reflection_probe_set_as_interior(probe, control.interior);
                rs->reflection_probe_set_enable_box_projection(probe, control.box_projection);
                rs->reflection_probe_set_blend_distance(
                        probe, control.interior ? INTERIOR_PROBE_BLEND_DISTANCE : PROBE_BLEND_DISTANCE);
                rs->reflection_probe_set_ambient_mode(
                        probe, control.interior ? RenderingServer::REFLECTION_PROBE_AMBIENT_DISABLED
                                                : RenderingServer::REFLECTION_PROBE_AMBIENT_ENVIRONMENT);
                rs->reflection_probe_set_update_mode(
                        probe, control.update_always ? RenderingServer::REFLECTION_PROBE_UPDATE_ALWAYS
                                                     : RenderingServer::REFLECTION_PROBE_UPDATE_ONCE);
                const RID probe_instance = rs->instance_create();
                rs->instance_set_base(probe_instance, probe);
                instance->probes.push_back(probe);
                instance->probe_instances.push_back(probe_instance);
                continue;
            }
            Node3D *root = _get_root(*instance);
            Node3D *node = root != nullptr
                                   ? Object::cast_to<Node3D>(root->get_node_or_null(NodePath(String(control.part))))
                                   : nullptr;
            if (node == nullptr) {
                continue;
            }
            ReflectionProbe *probe = memnew(ReflectionProbe);
            probe->set_size(control.size);
            probe->set_as_interior(control.interior);
            probe->set_enable_box_projection(control.box_projection);
            probe->set_blend_distance(control.interior ? INTERIOR_PROBE_BLEND_DISTANCE : PROBE_BLEND_DISTANCE);
            probe->set_ambient_mode(
                    control.interior ? ReflectionProbe::AMBIENT_DISABLED : ReflectionProbe::AMBIENT_ENVIRONMENT);
            probe->set_update_mode(
                    control.update_always ? ReflectionProbe::UPDATE_ALWAYS : ReflectionProbe::UPDATE_ONCE);
            node->add_child(probe, false, Node::INTERNAL_MODE_BACK);
            instance->probe_nodes.push_back(ObjectID(probe->get_instance_id()));
        }
        PhysicsServer3D *ps = PhysicsServer3D::get_singleton();
        for (const ShapePart &shape: instance->shapes) {
            const RID body = ps->body_create();
            ps->body_set_mode(body, PhysicsServer3D::BODY_MODE_KINEMATIC);
            ps->body_add_shape(body, shape.shape->get_rid());
            ps->body_set_collision_layer(body, shape.layer);
            ps->body_set_collision_mask(body, 0);
            ps->body_set_space(body, instance->space);
            instance->bodies.push_back(body);
        }
        // its emitters, of the particles of the SmokeServer, standing in the instance's scenario
        if (SmokeServer *smoke = SmokeServer::get_instance(); smoke != nullptr) {
            for (const EmitterControl &control: instance->emitter_controls) {
                const RID emitter = smoke->smoke_create(dynamic ? SmokeServer::KIND_DYNAMIC : SmokeServer::KIND_STATIC);
                smoke->smoke_set_source(emitter, control.source);
                smoke->smoke_set_sprite(emitter, smoke->smoke_material_get_sprite(control.material));
                smoke->smoke_set_scenario(emitter, instance->scenario);
                instance->emitters.push_back(emitter);
            }
        }
        instance->built = true;
        _apply(*instance);
        emit_signal(instance_built_signal, p_instance);
    }

    TypedArray<Material> SceneModelRenderingBackend::instance_get_materials(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, {});
        TypedArray<Material> materials;
        for (const MeshPart &mesh: instance->meshes) {
            for (int surface = 0; surface < mesh.mesh->get_surface_count(); ++surface) {
                const Ref<Material> material = mesh.mesh->surface_get_material(surface);
                if (material.is_valid() && !materials.has(material)) {
                    materials.push_back(material);
                }
            }
        }
        return materials;
    }

    Dictionary SceneModelRenderingBackend::instance_get_repeat(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, {});
        Dictionary repeat;
        Dictionary materials;
        repeat[ModelRenderingBackend::REPEAT_COUNT] = _repeat_count(*instance);
        repeat[ModelRenderingBackend::REPEAT_FIT] = instance->repeat.fit;
        repeat[ModelRenderingBackend::REPEAT_MATERIALS] = materials;
        if (instance->repeat.middle.is_empty()) {
            return repeat;
        }
        repeat[ModelRenderingBackend::REPEAT_STEP] = instance->repeat.step;
        for (const MeshPart &mesh: instance->meshes) {
            if (!mesh.path_names.has(instance->repeat.middle)) {
                continue;
            }
            // the way the copies go in the mesh's own frame
            const Vector3 step = _get_path_transform(*instance, mesh.path_names, mesh.path_transforms)
                                         .basis.inverse()
                                         .xform(instance->repeat.step);
            for (int surface = 0; surface < mesh.mesh->get_surface_count(); ++surface) {
                const Ref<Material> material = mesh.mesh->surface_get_material(surface);
                if (material.is_valid()) {
                    materials[material] = step;
                }
            }
        }
        return repeat;
    }

    void
    SceneModelRenderingBackend::instance_set_material_overrides(const RID &p_instance, const Dictionary &p_overrides) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->material_overrides.clear();
        for (const Variant &key: p_overrides.keys()) {
            const Ref<Material> material = key;
            if (material.is_valid()) {
                instance->material_overrides[material->get_rid()] = p_overrides[key];
            }
        }
        if (instance->built) {
            _apply(*instance);
        }
    }

    void SceneModelRenderingBackend::instance_set_repeat_count(const RID &p_instance, const int64_t p_count) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        if (instance->repeat_count == p_count) {
            return;
        }
        instance->repeat_count = p_count;
        // its copies made anew of the count, its end moved after them
        if (instance->built) {
            instance_build(p_instance);
        }
    }

    Variant SceneModelRenderingBackend::_channel_value(
            const InstanceData &p_instance, const StringName &p_channel, const Variant &p_default) {
        if (p_instance.channels.has(p_channel)) {
            return p_instance.channels[p_channel];
        }
        return p_instance.world_channels.get(p_channel, p_default);
    }

    void SceneModelRenderingBackend::_read_clips(Node *p_root, InstanceData &p_instance) {
        const TypedArray<Node> players = p_root->find_children("*", "AnimationPlayer", true, false);
        for (int index = 0; index < players.size(); ++index) {
            const AnimationPlayer *player = Object::cast_to<AnimationPlayer>(players[index]);
            const Node *moved = player->get_node_or_null(player->get_root_node());
            if (moved == nullptr) {
                continue;
            }
            for (const String &name: player->get_animation_list()) {
                const Ref<Animation> animation = player->get_animation(name);
                const Variant extras = animation.is_valid() && animation->has_meta(GltfAnimationExtras::EXTRAS_META)
                                               ? animation->get_meta(GltfAnimationExtras::EXTRAS_META)
                                               : Variant();
                const Variant playback = extras.get_type() == Variant::DICTIONARY
                                                 ? Dictionary(extras).get(PLAYBACK_KEY, Variant())
                                                 : Variant();
                if (playback.get_type() != Variant::DICTIONARY) {
                    continue;
                }
                const Dictionary data = playback;
                ClipControl clip;
                clip.animation = animation;
                clip.loop = String(data.get(PLAYBACK_MODE_KEY, String())) == PLAYBACK_LOOP;
                clip.source = String(data.get(CONTROL_SOURCE_KEY, String()));
                const Array input = data.get(PLAYBACK_INPUT_KEY, Array());
                const Array time = data.get(CONTROL_TIME_KEY, Array());
                clip.input_from = input.size() == 2 ? double(input[0]) : 0.0;
                clip.input_to = input.size() == 2 ? double(input[1]) : 1.0;
                clip.time_from = time.size() == 2 ? double(time[0]) : 0.0;
                clip.time_to = time.size() == 2 ? double(time[1]) : animation->get_length();
                clip.default_value = data.get(CONTROL_DEFAULT_KEY, 0.0);
                clip.speed = data.get(PLAYBACK_SPEED_KEY, 1.0);
                for (int32_t track = 0; track < animation->get_track_count(); ++track) {
                    const Animation::TrackType type = animation->track_get_type(track);
                    if (type != Animation::TYPE_POSITION_3D && type != Animation::TYPE_ROTATION_3D &&
                        type != Animation::TYPE_SCALE_3D) {
                        continue;
                    }
                    const NodePath path = animation->track_get_path(track);
                    Node *part = moved->get_node_or_null(NodePath(path.get_concatenated_names()));
                    if (part != nullptr) {
                        clip.tracks.push_back(
                                ClipTrack{
                                        StringName(String(p_root->get_path_to(part))),
                                        track,
                                        type,
                                });
                    }
                }
                p_instance.clip_controls.push_back(clip);
            }
        }
        // how often the model reads the clock: a clip looping every step, else its channels' unit
        Vector<StringName> sources;
        for (const PartControl &control: p_instance.part_controls) {
            sources.push_back(control.source);
        }
        for (const LightControl &control: p_instance.light_controls) {
            sources.push_back(control.source);
        }
        for (const ClipControl &clip: p_instance.clip_controls) {
            sources.push_back(clip.source);
            if (clip.loop) {
                p_instance.clock_rate = ModelRenderingServer::CLOCK_RATE_STEP;
            }
        }
        // a light blinking every step, one of hours every minute
        Vector<LightMode> modes;
        for (const LightControl &control: p_instance.light_controls) {
            modes.push_back(control.timing.mode);
        }
        for (const LensControl &control: p_instance.lens_controls) {
            modes.push_back(control.timing.mode);
        }
        for (const LightMode mode: modes) {
            if (mode == LIGHT_MODE_BLINK) {
                p_instance.clock_rate = ModelRenderingServer::CLOCK_RATE_STEP;
            } else if (mode == LIGHT_MODE_HOURS && p_instance.clock_rate == ModelRenderingServer::CLOCK_RATE_NONE) {
                p_instance.clock_rate = ModelRenderingServer::CLOCK_RATE_MINUTE;
            }
        }
        for (const StringName &source: sources) {
            if (p_instance.clock_rate == ModelRenderingServer::CLOCK_RATE_STEP) {
                break;
            }
            if (source == StringName(ModelRenderingServer::CLOCK_SECOND_CHANNEL)) {
                p_instance.clock_rate = ModelRenderingServer::CLOCK_RATE_SECOND;
            } else if (
                    String(source).begins_with(CLOCK_CHANNEL_PREFIX) &&
                    p_instance.clock_rate == ModelRenderingServer::CLOCK_RATE_NONE) {
                p_instance.clock_rate = ModelRenderingServer::CLOCK_RATE_MINUTE;
            }
        }
    }

    ModelRenderingServer::ClockRate SceneModelRenderingBackend::instance_get_clock_rate(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, ModelRenderingServer::CLOCK_RATE_NONE);
        return instance->clock_rate;
    }

    void SceneModelRenderingBackend::instance_set_world_channels(const RID &p_instance, const Dictionary &p_channels) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->world_channels = p_channels;
        if (!instance->built) {
            return;
        }
        if (_pose_channels(*instance)) {
            _apply(*instance);
            _probes_capture(*instance);
        } else {
            _apply_poses(*instance);
        }
    }

    void SceneModelRenderingBackend::instance_set_skins(
            const RID & /* p_instance */, const PackedStringArray & /* p_skins */) {
        // a scene is drawn whole, in its own materials
    }

    void
    SceneModelRenderingBackend::instance_set_replaceable_textures(const RID &p_instance, const Dictionary &p_textures) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->replaceable_textures = p_textures;
        _replace_materials(*instance);
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_painting(const RID &p_instance, const StringName &p_painting) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->painting = p_painting;
        _replace_materials(*instance);
        _apply(*instance);
    }

    void
    SceneModelRenderingBackend::instance_set_painting_materials(const RID &p_instance, const Dictionary &p_materials) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->painting_materials.clear();
        for (const Variant &own: p_materials.keys()) {
            const Ref<Material> material = own;
            if (material.is_valid()) {
                instance->painting_materials[material->get_rid()] = p_materials[own];
            }
        }
        _replace_materials(*instance);
        _apply(*instance);
    }

    Ref<Material> SceneModelRenderingBackend::_get_painting_material(
            const InstanceData &p_instance, const MeshPart &p_mesh, const int p_surface) {
        // a painting of the materials given over the model's own
        const Ref<Material> own = p_mesh.mesh->surface_get_material(p_surface);
        const Ref<Material> *given = own.is_valid() ? p_instance.painting_materials.getptr(own->get_rid()) : nullptr;
        if (given != nullptr) {
            return *given;
        }
        if (p_instance.painting.is_empty()) {
            return {};
        }
        const Dictionary surfaces = p_mesh.paintings.get(p_instance.painting, Dictionary());
        return surfaces.get(p_surface, Variant());
    }

    void SceneModelRenderingBackend::instance_set_options(
            const RID & /* p_instance */, const String & /* p_data_path */, const PackedStringArray & /* p_skins */,
            const Array & /* p_exclude_node_names */, const bool /* p_force_alpha */,
            const TypedArray<NodePath> & /* p_force_alpha_part_paths */, const int /* p_max_texture_size */,
            const bool /* p_low_poly_interior */) {
        // a scene is drawn whole, in its own materials
    }

    void SceneModelRenderingBackend::instance_set_scenario(const RID &p_instance, const RID &p_scenario) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->scenario = p_scenario;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_transform(const RID &p_instance, const Transform3D &p_transform) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->transform = p_transform;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_visible(const RID &p_instance, const bool p_visible) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->visible = p_visible;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_attach_object_instance_id(const RID &p_instance, const uint64_t p_id) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->attached_id = ObjectID(p_id);
    }

    void
    SceneModelRenderingBackend::instance_set_node_transform(const RID &p_instance, const Transform3D &p_transform) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->node_transform = p_transform;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_instancer(const RID &p_instance, const Instancer p_instancer) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->instancer = p_instancer;
        if (instance->built) {
            instance_build(p_instance);
        }
    }

    Transform3D SceneModelRenderingBackend::instance_get_transform(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, Transform3D());
        return instance->transform;
    }

    AABB SceneModelRenderingBackend::instance_get_aabb(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, AABB());
        AABB bounds;
        bool first = true;
        for (const MeshPart &mesh: instance->meshes) {
            AABB mesh_bounds =
                    _get_path_transform(*instance, mesh.path_names, mesh.path_transforms).xform(mesh.mesh->get_aabb());
            // a mesh of the middle part repeated, to its last copy
            if (!instance->repeat.middle.is_empty() && mesh.path_names.has(instance->repeat.middle)) {
                mesh_bounds =
                        mesh_bounds.merge(AABB(mesh_bounds.position + _repeat_end_shift(*instance), mesh_bounds.size));
            }
            bounds = first ? mesh_bounds : bounds.merge(mesh_bounds);
            first = false;
        }
        return bounds;
    }

    bool SceneModelRenderingBackend::instance_has_part(const RID &p_instance, const String &p_part) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, false);
        return instance->part_model_transforms.has(_part_path(*instance, p_part));
    }

    Transform3D
    SceneModelRenderingBackend::instance_get_part_transform(const RID &p_instance, const String &p_part) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, Transform3D());
        const Transform3D *transform = instance->part_model_transforms.getptr(_part_path(*instance, p_part));
        return transform != nullptr ? *transform : Transform3D();
    }

    /// An empty transform takes a part back to its own
    void SceneModelRenderingBackend::instance_set_part_poses(const RID &p_instance, const Dictionary &p_poses) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        const Array parts = p_poses.keys();
        for (int index = 0; index < parts.size(); ++index) {
            const Transform3D pose = p_poses[parts[index]];
            const StringName part = _part_path(*instance, parts[index]);
            if (pose == Transform3D()) {
                instance->part_poses.erase(part);
            } else {
                instance->part_poses[part] = pose;
            }
        }
        _apply(*instance);
    }

    void SceneModelRenderingBackend::glare_set_material(const Ref<Material> &p_material) {
        glare_material = p_material;
    }

    void SceneModelRenderingBackend::instance_set_channels(const RID &p_instance, const Dictionary &p_channels) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->channels = p_channels.duplicate();
        // a light or a lens of another level redrawn whole - its materials - and what the probes
        // captured of them captured anew, else only moved
        if (_pose_channels(*instance)) {
            _apply(*instance);
            _probes_capture(*instance);
        } else {
            _apply_poses(*instance);
        }
    }

    /// A probe's mode set anew captures it again (the engine's probe changed)
    void SceneModelRenderingBackend::_probes_capture(const InstanceData &p_instance) {
        RenderingServer *rs = RenderingServer::get_singleton();
        for (int index = 0; index < p_instance.probes.size(); ++index) {
            if (!p_instance.probe_controls[index].update_always) {
                rs->reflection_probe_set_update_mode(
                        p_instance.probes[index], RenderingServer::REFLECTION_PROBE_UPDATE_ONCE);
            }
        }
        for (const ObjectID &id: p_instance.probe_nodes) {
            ReflectionProbe *probe = Object::cast_to<ReflectionProbe>(ObjectDB::get_instance(id));
            if (probe != nullptr && probe->get_update_mode() == ReflectionProbe::UPDATE_ONCE) {
                probe->set_update_mode(ReflectionProbe::UPDATE_ONCE);
            }
        }
    }

    void SceneModelRenderingBackend::_interaction_read(
            const Dictionary &p_extras, const StringName &p_source, const double p_default, const StringName &p_part,
            InstanceData &p_instance) {
        const Variant interaction = p_extras.get(INTERACTION_KEY, Variant());
        if (interaction.get_type() != Variant::DICTIONARY) {
            return;
        }
        const Dictionary given = interaction;
        Dictionary part;
        part[INTERACTION_CAPTION_KEY] = given.get(INTERACTION_CAPTION_KEY, String());
        part[INTERACTION_STATES_KEY] = given.get(INTERACTION_STATES_KEY, DEFAULT_INTERACTION_STATES);
        part[INTERACTION_SOURCE_KEY] = p_source;
        part[CONTROL_DEFAULT_KEY] = p_default;
        part[INTERACTION_OPERATION_KEY] = StringName(given.get(INTERACTION_OPERATION_KEY, StringName()));
        part[INTERACTION_TARGET_KEY] = StringName(given.get(INTERACTION_TARGET_KEY, StringName()));
        p_instance.interactive_parts[p_part] = part;
    }

    bool SceneModelRenderingBackend::_part_control_read(const Dictionary &p_control, PartControl &p_part_control) {
        const Array axis = p_control.get(CONTROL_AXIS_KEY, Array());
        const String source = p_control.get(CONTROL_SOURCE_KEY, String());
        if (source.is_empty() || axis.size() != AXIS_COMPONENTS) {
            return false;
        }
        p_part_control.source = source;
        p_part_control.axis = Vector3(axis[0], axis[1], axis[2]).normalized();
        p_part_control.scale = p_control.get(CONTROL_SCALE_KEY, 1.0);
        p_part_control.offset = p_control.get(CONTROL_OFFSET_KEY, 0.0);
        p_part_control.default_value = p_control.get(CONTROL_DEFAULT_KEY, 0.0);
        p_part_control.time = MAX(0.0, static_cast<double>(p_control.get(CONTROL_TIME_KEY, 0.0)));
        p_part_control.easing = p_control.get(CONTROL_EASING_KEY, 1.0);
        const Array limits = p_control.get(CONTROL_LIMITS_KEY, Array());
        p_part_control.limited = limits.size() == LIMITS_BOUNDS;
        if (p_part_control.limited) {
            p_part_control.limit_min = limits[0];
            p_part_control.limit_max = limits[1];
        }
        return true;
    }

    TypedArray<Dictionary> SceneModelRenderingBackend::instance_get_part_controls(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, {});
        TypedArray<Dictionary> controls;
        for (const PartControl &control: instance->part_controls) {
            Dictionary described;
            described["part"] = control.part;
            described["source"] = control.source;
            described["time"] = control.time;
            described["default"] = control.default_value;
            described[CONTROL_EASING_KEY] = control.easing;
            controls.push_back(described);
        }
        return controls;
    }

    /// Kept across rebuilds; the parts turned so at once
    void SceneModelRenderingBackend::instance_set_part_levels(const RID &p_instance, const Dictionary &p_levels) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        for (const Variant &part: p_levels.keys()) {
            instance->part_levels[StringName(part)] = static_cast<double>(p_levels[part]);
        }
        _pose_channels(*instance);
        _apply_poses(*instance);
    }

    Dictionary SceneModelRenderingBackend::instance_get_interactive_parts(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, {});
        return instance->interactive_parts.duplicate(true);
    }

    float SceneModelRenderingBackend::_light_energy_scale(const InstanceData &p_instance) {
        if (p_instance.instance_kind != ModelRenderingServer::INSTANCE_KIND_STATIC) {
            return 1.0F;
        }
        return static_cast<float>(ProjectSettings::get_singleton()->get_setting(
                SCENERY_LIGHT_ENERGY_SETTING, DEFAULT_SCENERY_LIGHT_ENERGY));
    }

    /// The lights of the instances built optimized, as _apply() has set them - a directional one none
    TypedArray<Dictionary> SceneModelRenderingBackend::light_get_list() const {
        TypedArray<Dictionary> lights;
        for (const KeyValue<RID, InstanceData> &item: instances) {
            const InstanceData &instance = item.value;
            const float energy_scale = _light_energy_scale(instance);
            for (int index = 0; index < instance.light_instances.size(); ++index) {
                const LightControl &control = instance.light_controls[index];
                if (control.type == RenderingServer::LIGHT_DIRECTIONAL) {
                    continue;
                }
                const float *level = instance.light_levels.getptr(control.part);
                const float lit = level != nullptr ? *level : 0.0F;
                Dictionary light;
                light[ModelRenderingServer::LIGHT_INSTANCE] = item.key;
                light[ModelRenderingServer::LIGHT_MODEL] = instance.model_path.is_empty() && instance.model.is_valid()
                                                                   ? instance.model->get_path()
                                                                   : instance.model_path;
                light[ModelRenderingServer::LIGHT_NAME] = control.part;
                light[ModelRenderingServer::LIGHT_TYPE] = static_cast<int>(control.type);
                light[ModelRenderingServer::LIGHT_SCENARIO] = instance.scenario;
                light[ModelRenderingServer::LIGHT_POSITION] =
                        (instance.transform *
                         _get_path_transform(instance, control.path_names, control.path_transforms))
                                .origin;
                light[ModelRenderingServer::LIGHT_VISIBLE] =
                        instance.visible && lit > 0.0F && _is_path_visible(instance, control.path_names);
                light[ModelRenderingServer::LIGHT_SHADOW] = control.shadow;
                light[ModelRenderingServer::LIGHT_ENERGY] = control.energy * lit * energy_scale;
                light[ModelRenderingServer::LIGHT_RANGE] = control.params[RenderingServer::LIGHT_PARAM_RANGE];
                lights.push_back(light);
            }
        }
        return lights;
    }

    /// Its light groups' levels (_pose_channels()), by their channels
    Dictionary SceneModelRenderingBackend::instance_get_own_channels(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, {});
        Dictionary channels;
        for (const KeyValue<StringName, float> &level: instance->group_levels) {
            channels[String(level.key)] = level.value;
        }
        return channels;
    }

    /// Kept for its part's rebuilds (_read_node()); of a model built, its part turned so at once
    void SceneModelRenderingBackend::instance_set_part_rotation_control(
            const RID &p_instance, const StringName &p_part, const Dictionary &p_control) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->rotation_overrides[p_part] = p_control.duplicate(true);
        const StringName path = _part_path(*instance, p_part);
        if (!instance->part_model_transforms.has(path)) {
            return;
        }
        for (int64_t index = instance->part_controls.size() - 1; index >= 0; --index) {
            if (instance->part_controls[index].part == path) {
                instance->part_controls.remove_at(index);
            }
        }
        PartControl rotation;
        if (_part_control_read(p_control, rotation)) {
            rotation.part = path;
            instance->part_controls.push_back(rotation);
        }
        _pose_channels(*instance);
        _apply_poses(*instance);
    }

    void SceneModelRenderingBackend::instance_set_part_visible(
            const RID &p_instance, const String &p_part, const bool p_visible) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->part_visible[_part_path(*instance, p_part)] = p_visible;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_part_material_override(
            const RID &p_instance, const String &p_part, const Ref<Material> &p_material) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->part_materials[_part_path(*instance, p_part)] = p_material;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_part_emission_energy(
            const RID &p_instance, const String &p_part, const float p_energy) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->part_emission[_part_path(*instance, p_part)] = p_energy;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_emission_energy(const RID &p_instance, const float p_energy) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->emission_energy = p_energy;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_layer_mask(const RID &p_instance, const uint32_t p_mask) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->layer_mask = p_mask;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_space(const RID &p_instance, const RID &p_space) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->space = p_space;
        PhysicsServer3D *ps = PhysicsServer3D::get_singleton();
        for (const RID &body: instance->bodies) {
            ps->body_set_space(body, p_space);
        }
    }

    bool
    SceneModelRenderingBackend::instance_has_light(const RID & /* p_instance */, const String & /* p_light */) const {
        return false;
    }

    /// A light forced on or off by its group or its node's path, over its mode: drawn so at once, as of
    /// a channel set
    void
    SceneModelRenderingBackend::instance_set_lights_state(const RID &p_instance, const Dictionary &p_lights_state) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->lights_state = p_lights_state.duplicate();
        if (_pose_channels(*instance)) {
            _apply(*instance);
            _probes_capture(*instance);
        }
    }

    void SceneModelRenderingBackend::instance_set_lights_dimmed(
            const RID & /* p_instance */, const Dictionary & /* p_lights_dimmed */, const float /* p_multiplier */) {}

    void SceneModelRenderingBackend::instance_set_lights_colors(
            const RID & /* p_instance */, const Dictionary & /* p_lights_colors */) {}

    /// A scene has no lights to draw the head with; the head goes with the instance
    void SceneModelRenderingBackend::instance_attach_signal_head(const RID &p_instance, const RID &p_signal_head) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->signal_head = p_signal_head;
    }

    RID SceneModelRenderingBackend::signal_head_get_instance(const RID &p_signal_head) const {
        for (const KeyValue<RID, InstanceData> &item: instances) {
            if (item.value.signal_head == p_signal_head) {
                return item.key;
            }
        }
        return RID();
    }

    void
    SceneModelRenderingBackend::instance_set_material_overlay(const RID &p_instance, const Ref<Material> &p_material) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->overlay = p_material;
        _apply(*instance);
    }

    void SceneModelRenderingBackend::instance_set_shader_parameter(
            const RID &p_instance, const StringName &p_name, const Variant &p_value) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        // a null is set too: it takes the uniform off what is drawn
        instance->shader_parameters[p_name] = p_value;
        _apply(*instance);
    }

    Ref<Material> SceneModelRenderingBackend::instance_get_material_overlay(const RID &p_instance) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, Ref<Material>());
        return instance->overlay;
    }

    /// Against the triangles of its visible meshes, posed
    Dictionary SceneModelRenderingBackend::instance_intersect_segment(
            const RID &p_instance, const Vector3 &p_from, const Vector3 &p_to) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, Dictionary());
        return _intersect_meshes(*instance, StringName(), p_from, p_to);
    }

    Dictionary SceneModelRenderingBackend::instance_part_intersect_segment(
            const RID &p_instance, const StringName &p_part, const Vector3 &p_from, const Vector3 &p_to) const {
        const InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL_V(instance, Dictionary());
        const StringName path = _part_path(*instance, p_part);
        ERR_FAIL_COND_V_MSG(
                !instance->part_model_transforms.has(path), Dictionary(), vformat("No part %s in the model.", p_part));
        return _intersect_meshes(*instance, path, p_from, p_to);
    }

    void SceneModelRenderingBackend::instance_set_part_material_overlay(
            const RID &p_instance, const StringName &p_part, const Ref<Material> &p_material) {
        InstanceData *instance = instances.getptr(p_instance);
        ERR_FAIL_NULL(instance);
        instance->overlay_part = p_material.is_valid() ? p_part : StringName();
        instance->part_overlay = p_material;
        _apply(*instance);
    }

    Ref<Material>
    SceneModelRenderingBackend::_get_mesh_overlay(const InstanceData &p_instance, const MeshPart &p_mesh) const {
        if (p_instance.overlay.is_valid() || p_instance.overlay_part.is_empty()) {
            return p_instance.overlay;
        }
        return p_mesh.path_names.has(_part_path(p_instance, p_instance.overlay_part)) ? p_instance.part_overlay
                                                                                      : Ref<Material>();
    }

    Dictionary SceneModelRenderingBackend::_intersect_meshes(
            const InstanceData &p_instance, const StringName &p_part_path, const Vector3 &p_from,
            const Vector3 &p_to) const {
        Geometry3D *geometry = Geometry3D::get_singleton();
        Dictionary nearest;
        real_t nearest_distance = Math::INF;
        for (const MeshPart &mesh: p_instance.meshes) {
            if (!_is_path_visible(p_instance, mesh.path_names) ||
                (!p_part_path.is_empty() && !mesh.path_names.has(p_part_path))) {
                continue;
            }
            const Transform3D transform =
                    p_instance.transform * _get_path_transform(p_instance, mesh.path_names, mesh.path_transforms);
            const PackedVector3Array faces = mesh.mesh->get_faces();
            for (int64_t index = 0; index + 2 < faces.size(); index += 3) {
                const Variant hit = geometry->segment_intersects_triangle(
                        p_from, p_to, transform.xform(faces[index]), transform.xform(faces[index + 1]),
                        transform.xform(faces[index + 2]));
                if (!(hit.get_type() == Variant::VECTOR3)) {
                    continue;
                }
                const Vector3 position = hit;
                const real_t distance = p_from.distance_to(position);
                if (distance < nearest_distance) {
                    nearest_distance = distance;
                    nearest["position"] = position;
                    nearest["distance"] = distance;
                }
            }
        }
        return nearest;
    }
} // namespace godot
